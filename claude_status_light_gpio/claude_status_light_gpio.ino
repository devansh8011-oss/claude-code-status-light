/*
 * Claude Code Status Light - 3 separate LEDs build (variant)
 * ------------------------------------------------------------------
 * This is the discrete-LED version. If you have a WS2812 / NeoPixel strip
 * instead, use the main sketch in claude_status_light/ -- both behave
 * identically from Claude Code's point of view (same endpoints, same states).
 *
 * ESP32 DevKit (30-pin) + 3 LEDs (red / yellow / green), each via a 220 ohm
 * resistor to GND. Shows Claude Code's state over your local Wi-Fi:
 *
 *   GREEN solid    -> session open, Claude idle/finished (waiting for you)   /idle
 *   YELLOW solid   -> Claude working, nothing needed                         /working
 *   RED fast blink -> Claude waiting for your permission (most important)    /permission
 *   ALL OFF        -> no Claude Code session running                         /off
 *
 * Only one LED is ever on at a time.
 *
 * HTTP endpoints (plain GET):
 *   /idle /working /permission /off   -> set state
 *   /status                           -> current state as plain text
 *
 * Reachable at http://claude-light.local (mDNS) or http://<device-ip>.
 *
 * Board: "ESP32 Dev Module" (Arduino IDE, ESP32 core by Espressif).
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>

// ---------- Pin configuration (change here if you rewire) ----------
#define PIN_RED     25
#define PIN_YELLOW  26
#define PIN_GREEN   27

// ---------- Wi-Fi credentials (2.4 GHz network) ----------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";       // your 2.4 GHz network name (may contain spaces)
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";   // your Wi-Fi password

// ---------- Optional: static IP ----------
// By default the device uses DHCP (the router assigns the IP). To pin a fixed
// address, uncomment this block AND the WiFi.config(...) line in connectWifi().
// Match the values to your network: gateway is usually your router (e.g.
// 192.168.0.1), and the IP must be free / outside the router's DHCP pool.
// IPAddress STATIC_IP (192, 168, 0, 200);
// IPAddress GATEWAY   (192, 168, 0, 1);
// IPAddress SUBNET    (255, 255, 255, 0);
// IPAddress DNS_SERVER(192, 168, 0, 1);

// ---------- mDNS hostname -> http://claude-light.local ----------
const char* MDNS_HOSTNAME = "claude-light";

// ---------- Blink timing for the permission state ----------
const unsigned long BLINK_INTERVAL_MS = 100;   // 100 ms on / 100 ms off

// ---------- State ----------
enum State { STATE_OFF, STATE_IDLE, STATE_WORKING, STATE_PERMISSION };
State currentState = STATE_OFF;

WebServer server(80);

// Non-blocking blink bookkeeping (only used in STATE_PERMISSION)
unsigned long lastBlinkToggle = 0;
bool redBlinkOn = false;

// Wi-Fi reconnect bookkeeping (non-blocking)
unsigned long lastWifiCheck = 0;
const unsigned long WIFI_CHECK_INTERVAL_MS = 5000;

// ---------- LED helpers ----------
// Drives all three LEDs at once. LEDs are active-HIGH (anode via resistor to pin,
// cathode to GND is the usual wiring; here pin HIGH = lit).
void setLeds(bool red, bool yellow, bool green) {
  digitalWrite(PIN_RED,    red    ? HIGH : LOW);
  digitalWrite(PIN_YELLOW, yellow ? HIGH : LOW);
  digitalWrite(PIN_GREEN,  green  ? HIGH : LOW);
}

const char* stateName(State s) {
  switch (s) {
    case STATE_IDLE:       return "idle";
    case STATE_WORKING:    return "working";
    case STATE_PERMISSION: return "permission";
    default:               return "off";
  }
}

// Applies the solid-LED part of a state immediately. The blinking for
// STATE_PERMISSION is handled in loop() so the web server stays responsive.
void setState(State s) {
  currentState = s;
  switch (s) {
    case STATE_IDLE:       setLeds(false, false, true);  break;  // green
    case STATE_WORKING:    setLeds(false, true,  false); break;  // yellow
    case STATE_PERMISSION:                                        // red blink
      // Start the blink cycle immediately in the "on" phase.
      redBlinkOn = true;
      lastBlinkToggle = millis();
      setLeds(true, false, false);
      break;
    case STATE_OFF:
    default:               setLeds(false, false, false); break;  // all off
  }
  Serial.print("[state] -> ");
  Serial.println(stateName(s));
}

// ---------- HTTP handlers ----------
void handleIdle()       { setState(STATE_IDLE);       server.send(200, "text/plain", "idle"); }
void handleWorking()    { setState(STATE_WORKING);    server.send(200, "text/plain", "working"); }
void handlePermission() { setState(STATE_PERMISSION); server.send(200, "text/plain", "permission"); }
void handleOff()        { setState(STATE_OFF);        server.send(200, "text/plain", "off"); }
void handleStatus()     { server.send(200, "text/plain", stateName(currentState)); }
void handleRoot()       { server.send(200, "text/plain", "Claude status light. State: " + String(stateName(currentState))); }
void handleNotFound()   { server.send(404, "text/plain", "not found"); }

// ---------- Wi-Fi ----------
void connectWifi() {
  Serial.print("[wifi] connecting to \"");
  Serial.print(WIFI_SSID);
  Serial.println("\" ...");
  WiFi.mode(WIFI_STA);
  // Static IP (optional): uncomment with the block near the top of the file.
  // WiFi.config(STATIC_IP, GATEWAY, SUBNET, DNS_SERVER);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Wait up to ~15 s for the initial connection (setup only; loop() handles drops).
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("[wifi] connected. IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("[wifi] not connected yet; will keep retrying in loop().");
  }
}

void startMDNS() {
  if (MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.print("[mdns] started: http://");
    Serial.print(MDNS_HOSTNAME);
    Serial.println(".local");
  } else {
    Serial.println("[mdns] failed to start (use the IP address instead).");
  }
}

// ---------- Boot test sequence: red -> yellow -> green -> off ----------
void bootTest() {
  setLeds(true,  false, false); delay(300);
  setLeds(false, true,  false); delay(300);
  setLeds(false, false, true);  delay(300);
  setLeds(false, false, false);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("[boot] Claude Code status light starting");

  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_YELLOW, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);

  bootTest();                 // quick red/yellow/green self-test, then off
  setState(STATE_OFF);        // start dark (no session yet)

  connectWifi();
  startMDNS();

  server.on("/idle",       handleIdle);
  server.on("/working",    handleWorking);
  server.on("/permission", handlePermission);
  server.on("/off",        handleOff);
  server.on("/status",     handleStatus);
  server.on("/",           handleRoot);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("[http] server started on port 80");
}

void loop() {
  server.handleClient();

  // Non-blocking red blink while waiting for permission.
  if (currentState == STATE_PERMISSION) {
    unsigned long now = millis();
    if (now - lastBlinkToggle >= BLINK_INTERVAL_MS) {
      lastBlinkToggle = now;
      redBlinkOn = !redBlinkOn;
      digitalWrite(PIN_RED, redBlinkOn ? HIGH : LOW);
    }
  }

  // Non-blocking Wi-Fi watchdog: if the link drops, kick off a reconnect.
  unsigned long now = millis();
  if (now - lastWifiCheck >= WIFI_CHECK_INTERVAL_MS) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("[wifi] link down; reconnecting...");
      WiFi.reconnect();
    }
  }
}

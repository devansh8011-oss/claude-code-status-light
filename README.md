# Claude Code Status Light

A physical desk lamp for [Claude Code](https://claude.com/claude-code). Kick off a task, walk away, and an LED tells you what Claude is doing — so you only come back when it actually needs you.

| Light | Meaning | Endpoint |
|-------|---------|----------|
| 🟢 Green solid    | Session open, Claude idle/finished — your move | `/idle` |
| 🟡 Yellow solid   | Claude is working, nothing needed              | `/working` |
| 🔴 Red fast blink | Claude is **waiting for your permission**      | `/permission` |
| ⚫ All off        | No Claude Code session running                 | `/off` |

Only one light is ever lit.

## Two ways to build it

The project ships **two interchangeable firmware sketches** — pick whichever matches the hardware you have. They behave identically from Claude Code's side (same Wi-Fi endpoints, same states, same hooks); only the LED wiring and the LED half of the code differ.

| Build | Hardware | Sketch |
|---|---|---|
| **A — WS2812 LED strip** (main) | ESP32 + a WS2812 / NeoPixel addressable strip | [`claude_status_light/claude_status_light.ino`](claude_status_light/claude_status_light.ino) |
| **B — 3 separate LEDs** | ESP32 + 3 LEDs + 3 × 220 Ω resistors | [`claude_status_light_gpio/claude_status_light_gpio.ino`](claude_status_light_gpio/claude_status_light_gpio.ino) |

Both need only an ESP32 on your 2.4 GHz Wi-Fi. Flash one sketch, set the hooks, done.

## How it works

Claude Code fires a [hook](https://code.claude.com/docs/en/hooks) on each lifecycle event. The hook makes a one-second, fire-and-forget HTTP request to the ESP32 on your Wi-Fi, and the ESP32 lights the matching color. The ESP32 just exposes URLs and drives LEDs — it has no idea what's calling it, so the same device works with any tool that can hit an HTTP endpoint.

```
Claude Code event ──► hook runs curl.exe ──► Wi-Fi/HTTP ──► ESP32 web server ──► LED
```

| Claude Code event | Endpoint | Light |
|---|---|---|
| `SessionStart` | `/idle` | 🟢 |
| `UserPromptSubmit` | `/working` | 🟡 |
| `PreToolUse` | `/working` | 🟡 |
| `Notification` (matcher `permission_prompt`) | `/permission` | 🔴 |
| `Stop` | `/idle` | 🟢 |
| `SessionEnd` | `/off` | ⚫ |

Each hook uses `--connect-timeout 1 --max-time 1` and `onFailure: continue`, so if the ESP32 is off or unreachable the request fails in ~1 second and **Claude Code is never blocked or slowed down**.

---

## Build A — WS2812 LED strip (main)

### Hardware

- ESP32 DevKit (30-pin)
- A WS2812 / WS2812B / NeoPixel addressable LED strip (any length — the sketch uses a few of its pixels)
- 3 jumper wires

### Wiring

An addressable strip has just **one data line** (plus power and ground). Data flows in one direction, from the `DIN` end:

| Strip pad | ESP32 |
|---|---|
| `DIN` (data in) | GPIO 13 |
| `5V` / `VCC`    | 5V / VIN |
| `GND`           | GND |

```
ESP32 GPIO13 ──────► DIN ┌──────────────────┐
ESP32 5V     ──────► 5V  │  WS2812 strip    │
ESP32 GND    ──────► GND └──────────────────┘
```

> A handful of pixels runs fine on the ESP32's 5V pin over USB. For a long/bright strip, power it from a separate 5V supply (common ground with the ESP32) instead.

### Pixel mapping

The sketch lights three pixels and leaves the rest dark. The defaults assume a 5-pixel strip using the middle three (top and bottom left off); change these near the top of the sketch to match your strip:

```cpp
#define NUM_PIXELS 5      // how many pixels your strip has
#define PIX_GREEN  1      // which pixel shows green (idle)
#define PIX_YELLOW 2      // which pixel shows yellow (working)
#define PIX_RED    3      // which pixel shows red (permission)
```

Pixel index 0 is the `DIN` end. If the wrong end lights up, flip the indices. If red and green look swapped, change `NEO_GRB` to `NEO_RGB` in the `Adafruit_NeoPixel strip(...)` line.

### Library

Install **Adafruit NeoPixel** from the Arduino Library Manager (*Tools → Manage Libraries → search "Adafruit NeoPixel" → Install*).

---

## Build B — 3 separate LEDs

### Hardware

- ESP32 DevKit (30-pin)
- 3 LEDs (red, yellow, green)
- 3 × 220 Ω resistors
- Breadboard + jumper wires

### Wiring

Each LED: **GPIO → 220 Ω resistor → LED anode (long leg)**, **LED cathode (short leg) → GND**.

| LED    | GPIO | Resistor | To  |
|--------|------|----------|-----|
| Red    | 25   | 220 Ω    | GND |
| Yellow | 26   | 220 Ω    | GND |
| Green  | 27   | 220 Ω    | GND |

```
GPIO25 ──[220Ω]──▶|── GND   (red)
GPIO26 ──[220Ω]──▶|── GND   (yellow)
GPIO27 ──[220Ω]──▶|── GND   (green)
                  LED
```

Pins are `#define`d at the top of the sketch if you rewire. No extra library needed.

---

## Firmware setup (Arduino IDE)

1. Install ESP32 board support: *File → Preferences → Additional Boards Manager URLs* →
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
   then *Tools → Board → Boards Manager* → install **esp32 by Espressif Systems**.
2. Open the sketch for your build (`claude_status_light/` for the strip, `claude_status_light_gpio/` for separate LEDs). For the strip, also install the **Adafruit NeoPixel** library.
3. Set your Wi-Fi details near the top (**2.4 GHz network required** — the ESP32 has no 5 GHz radio):
   ```cpp
   const char* WIFI_SSID     = "YOUR_WIFI_SSID";
   const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
   ```
4. *Tools → Board* → **ESP32 Dev Module**, select the COM port, and **Upload**.
5. Open *Serial Monitor* at **115200 baud**. You'll see the boot self-test (red → yellow → green), the assigned IP, and `http://claude-light.local` once connected. Note the IP in case `.local` doesn't resolve on your network.

### Static IP (optional)

By default the device uses DHCP, so the router picks its IP. On Windows, `.local` (mDNS) names often don't resolve, so it's common to point the hooks at the IP directly — and a fixed IP keeps that from breaking on reboot. Two ways to fix the IP:

- **Router DHCP reservation** (recommended, no code change): bind the ESP32's MAC to an IP in your router's admin page.
- **Static IP in firmware**: uncomment the `STATIC_IP` / `GATEWAY` / `SUBNET` / `DNS_SERVER` block near the top of the sketch and the `WiFi.config(...)` line in `connectWifi()`. Match the values to your network (gateway is usually your router, e.g. `192.168.0.1`) and pick an address that's free / outside the DHCP pool to avoid conflicts.

If you use a fixed IP, set the hook URLs to `http://<that-ip>/...` instead of `claude-light.local`.

### Endpoints

`/idle` · `/working` · `/permission` · `/off` set the state; `/status` returns the current state as plain text (handy for testing). Test from a browser or:

```bash
curl.exe http://claude-light.local/permission
curl.exe http://claude-light.local/status
```

## Claude Code hooks

Merge the contents of [`hooks.example.json`](hooks.example.json) into your user settings at `~/.claude/settings.json`, then restart Claude Code. If `claude-light.local` doesn't resolve on your machine, replace it with the ESP32's IP address in all six commands. The hooks are identical for both builds.

> The example calls `curl.exe` (built into Windows 10/11). On macOS/Linux use `curl` and drop `-o NUL` (use `-o /dev/null`).

## Notes

- The firmware is non-blocking: the red blink runs on `millis()` so the web server stays responsive, and a watchdog auto-reconnects Wi-Fi if it drops.
- The `permission_prompt` notification fires a few seconds after a prompt goes unanswered, so red appears shortly after Claude pauses for approval — ideal for the "I walked away" case.

## License

MIT

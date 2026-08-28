# DLD640 Controller — ESP32 Firmware (Arduino IDE)

Arduino-framework firmware for controlling a Dali D8X3C/D8X3N thermal core
(DLD640/DLD384 sensor) from an ESP32, with a small web UI for the key
remote and config menu.

This folder is a normal Arduino IDE sketch: `DLD640Controller.ino` plus its
`.h`/`.cpp` files sit flat in the same directory (Arduino IDE compiles every
source file it finds next to the `.ino` automatically — no manual project
file needed). `data/index.html` is uploaded separately to the ESP32's
LittleFS filesystem, not compiled.

## Board settings for this specific chip

Confirmed via `esptool`: ESP32-S3 (QFN56), 16MB flash (quad, 4 data lines),
8MB embedded PSRAM, native USB-Serial/JTAG. In Arduino IDE (Tools menu),
set:

| Setting | Value | Why |
|---|---|---|
| Board | ESP32S3 Dev Module | matches the chip |
| USB CDC On Boot | **Enabled** | without this, `Serial.print()` goes nowhere on native USB and the Serial Monitor stays blank |
| Flash Size | 16MB | matches the detected flash |
| Flash Mode | QIO | matches "quad, 4 data lines" from the eFuse readout |
| PSRAM | **OPI PSRAM** | this chip's 8MB embedded PSRAM is Octal on N16R8-class modules, not Quad — picking the wrong one won't fail to compile, it'll boot-loop or corrupt PSRAM at runtime |
| Partition Scheme | any 16MB scheme with a SPIFFS/FFat data partition (e.g. "16M Flash (2MB APP/12.9MB FATFS)") | needs enough space for LittleFS to hold `data/index.html`; the exact size doesn't matter much since the web UI is only ~35KB |

**No pin changes needed.** This chip's reserved ranges are GPIO26–32
(SPI flash, always), GPIO33–37 (Octal PSRAM, since this module has it),
GPIO19–20 (native USB D-/D+, in use since USB mode is USB-Serial/JTAG),
and the strapping pins GPIO0/3/45/46. The project's pins (16, 17, 21, 22, 2)
don't fall in any of those ranges.

The PlatformIO project (`platformio.ini`) has an `[env:esp32-s3]` section
already set up with the equivalent flags (`qio_opi` memory type, 16MB flash,
`default_16MB.csv` partitions, `ARDUINO_USB_CDC_ON_BOOT=1`) if you'd rather
build from the command line or VSCode.

## Build & flash

1. **Board support**: install "esp32 by Espressif Systems" via
   Boards Manager if you haven't already.
2. **Libraries**: install via Library Manager —
   - **ArduinoJson** (by Benoit Blanchon, v7.x)
   - **U8g2** (by oliver, v2.35.x) — drives the status OLED
3. **Board**: select **ESP32 Dev Module** (or your specific board) under
   Tools → Board.
4. **Upload the web UI**: install a LittleFS upload tool for your IDE
   version —
   - IDE 1.8.x: "ESP32 Sketch Data Upload" (Tools menu, after installing
     the `arduino-esp32fs-plugin`)
   - IDE 2.x: the `arduino-littlefs-upload` extension

   Either way, it uploads everything in `data/` (just `index.html` here) to
   the board's flash filesystem. Do this once, and again whenever you edit
   `data/index.html`.
5. **Flash the firmware** as normal (Upload button). Open the Serial
   Monitor at 115200 baud to see Wi-Fi connect status and the assigned IP.

## Selecting the hardware variant

Set in `config.h`:
```cpp
#define BOARD_VARIANT BOARD_VARIANT_BACKPACK_UART   // or BOARD_VARIANT_BARE_I2C
```
This is compile-time, not a runtime toggle — the two hardware variants are
wired completely differently, so pick one and re-flash to switch.

## Pin mapping

Edit `pin_config.h` to match your actual wiring — the defaults below are a
starting point, not a guarantee for your specific board/backpack.

### Backpack / UART variant
| Signal | ESP32 pin | Core header pin |
|---|---|---|
| RX2 (core → ESP32) | GPIO16 | J2 pin 44 (FPGA_TXD) |
| TX2 (ESP32 → core) | GPIO17 | J2 pin 45 (FPGA_TXD, labeled "reception" in the manual) |
| Core reset (optional) | — (unused, -1) | only if your backpack exposes one |

### Bare module / I2C variant
| Signal | ESP32 pin |
|---|---|
| SDA | GPIO21 |
| SCL | GPIO22 |

I2C GPIO expander (PCF8574 assumed) at address `0x20`, bits mapped to the
core's KEY1–KEY5 header pins:

| Expander bit | Core key | J2 pin |
|---|---|---|
| 0 | + | 5 (KEY1) |
| 1 | − | 6 (KEY2) |
| 2 | F | 7 (KEY3) |
| 3 | M | 3 (KEY4) |
| 4 | C | 4 (KEY5) |

**"S" has no confirmed pin on the J2 header** — the D8X3C manual only lists
5 key pins (KEY1–KEY5 = +, −, F, M, C). Until verified otherwise on real
hardware, `sendKey('S')` on the I2C variant logs a warning and does
nothing. On the UART variant it's still sent as `KBD,S` since the core
might accept it as a protocol-level key even without a dedicated physical
pin — untested.

### Common
| Signal | ESP32 pin |
|---|---|
| Status LED | GPIO2 (most dev boards' onboard LED) |

### Status OLED — JMD 1.3" I2C display
| Signal | ESP32 pin |
|---|---|
| SDA | GPIO21 (shares the keypad expander's bus on the I2C variant, or its own bus on the UART variant) |
| SCL | GPIO22 |

**Assumption, not a confirmed spec:** this module is treated as an
SH1106-controller 128×64 panel at I2C address `0x3C` — the common
controller/address pairing sold under the "1.3 inch I2C OLED" label
(as opposed to 0.96" boards, which are usually SSD1306). If the screen
stays blank or shows garbage, the constructor line at the top of
`display.cpp` is the first thing to check:
```cpp
static U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(...);
```
Swap in `U8G2_SSD1306_128X64_NONAME_F_HW_I2C` or `U8G2_SSD1309_128X64_NONAME0_F_HW_I2C`
if your unit turns out to use one of those instead.

The display shows the same 5 lines, in the same order, as the web UI's
"Status Display" panel — header (link + health), spot temp, gain/zoom/
emissivity, temperature range gear, and grey min/avg/max. If you add or
reorder a field on one side (`display.cpp`'s `update()` or
`renderMiniDisplay()` in `data/index.html`), update the other to match.
There's no direct link-health signal for the UART variant — the "OK"/
"DOWN" header is a proxy based on whether telemetry has come back
recently (`DISPLAY_LINK_STALE_MS` in `config.h`), not a true heartbeat.
On the I2C keypad-only variant there's no response channel at all, so it
always shows "OK" once the keypad expander is up.

## UART polling / pacing

`config.h` has two related constants — don't confuse them:

- `DALI_MIN_COMMAND_SPACING_MS` (120ms default) — the floor between *any*
  two outgoing frames, whatever triggered them (key press, macro, web
  command, or telemetry poll). This is enforced once, inside the queue in
  `uart_core_link.cpp`, so nothing can bypass it — this is what fixes the
  earlier problem where only the telemetry timer was paced and key presses
  or macros could still jump ahead of it and flood the link.
- `TELEMETRY_POLL_INTERVAL_MS` (1000ms default) — how often the telemetry
  poller enqueues its *next* round-robin status request (`GTV` / `QYA` /
  `QYI` / `QYM`, one per interval, not all four at once). It still goes
  through the same queue and spacing floor as everything else.

Neither value is a measured spec — the core's real command turnaround time
isn't published anywhere (not in the D8X3C manual, not on the RECESSIM
wiki). Treat both as starting points to tune against your actual hardware:
if responses start arriving late or garbled, raise them; if the core keeps
up fine, you can lower them.

## What's stubbed / not wired up yet

- `data/index.html` now calls the real API: `GET /status` (polled every
  1.5s for link state + telemetry), `GET`/`POST /config` (loads on page
  load, saves on every stepper/cycle change), `POST /key` (key remote +
  macros), `POST /cmd` (raw console), and `GET /debug` (polled while the
  debug panel is open). It no longer simulates responses locally.
- `POST /config` updates the ESP32-side cached settings and persists them
  to NVS (`Preferences`), but does **not** yet push each field to the core
  over UART — that mapping (e.g. gain → `SCO`, brightness → `IBR`) needs to
  be added per-field as you verify each command against real hardware. The
  UI will show the value change locally and save it, but nothing physically
  happens on the camera until that mapping exists.
- "Alarm mode" (No/Level/Point) is UI-only — there's no backing field in
  `AppState` yet, so changing it doesn't persist or call the API.
- Comm settings (`BAC` / baud / protocol) are intentionally **not**
  reachable from the web UI or the `/cmd` API — `handleCmd()` rejects
  `BAC` outright, server-side, with no unlock path.
- No live video feed — see the project outline for why (640×480×14-bit at
  25fps is unlikely to be feasible to decode/serve from the ESP32 alone).

## File overview

| File | Purpose |
|---|---|
| `DLD640Controller.ino` | `setup()`/`loop()`, wires everything together |
| `config.h` | Wi-Fi, UART pacing/polling, board variant selector |
| `pin_config.h` | GPIO/I2C pin mapping for both hardware variants |
| `core_link.h` / `core_link_factory.cpp` | `ICoreLink` interface + factory picking UART or I2C impl |
| `uart_core_link.h/.cpp` | UART queue, pacing, TX/RX pump |
| `i2c_keypad_link.h/.cpp` | I2C expander key-press emulation |
| `dali_protocol.h/.cpp` | Frame builder + streaming parser (STX/len/checksum/ETX) |
| `telemetry.h/.cpp` | Round-robin `GTV`/`QYA`/`QYI`/`QYM` poller |
| `display.h/.cpp` | Drives the JMD 1.3" I2C OLED, mirroring the web UI's telemetry panel |
| `app_state.h/.cpp` | Config fields persisted to NVS |
| `web_server.h/.cpp` | HTTP routes + LittleFS static serving |
| `data/index.html` | Web UI (front-end only for now, see above) |

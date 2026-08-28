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

**No pin changes needed for UART/status LED.** This chip's reserved ranges are
GPIO26–32 (SPI flash, always), GPIO33–37 (Octal PSRAM, since this module has
it), GPIO19–20 (native USB D-/D+, in use since USB mode is USB-Serial/JTAG),
and the strapping pins GPIO0/3/45/46. The UART pins (16, 17) and status LED
(2) don't fall in any of those ranges. The I2C bus (GPIO0/1, see below) was
moved there deliberately — see the pin mapping section for why GPIO0 is fine
here despite being a strapping pin.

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

## Hardware

Single link type now: UART to the Dali core. The earlier "bare module +
I2C GPIO-expander keypad" variant has been removed — it was never
confirmed against real hardware, and this project only needs one link
type. `core_link.h`'s `ICoreLink` interface is still the extension point
if a different link type is ever worth adding back.

## Pin mapping

Edit `pin_config.h` to match your actual wiring. All pins are declared
unconditionally now — no `#if`/board-variant branching to navigate.

| Signal | ESP32 pin | Core header pin |
|---|---|---|
| UART2 RX (core → ESP32) | GPIO16 | J2 pin 44 (FPGA_TXD) |
| UART2 TX (ESP32 → core) | GPIO17 | J2 pin 45 (FPGA_TXD, labeled "reception" in the manual) |
| Core reset (optional) | — (unused, -1) | only if your backpack exposes one |
| I2C SDA | GPIO0 | — (status OLED + general I2C scanning, see below) |
| I2C SCL | GPIO1 | — |
| Status LED | GPIO2 | most dev boards' onboard LED |

**GPIO0 is this chip's boot-mode strapping pin** — pulled low at
power-on/reset, it forces download mode instead of a normal boot. I2C
idles high via pull-ups, so this is normally fine once the board is
running; if you ever see intermittent boot failures (board won't come up
normally, only reflashes), moving SDA off GPIO0 is the first thing to try.
GPIO1 has no such restriction.

**"S" has no confirmed pin on the D8X3C core itself** — the manual only
lists 5 key pins on the J2 header (KEY1–KEY5 = +, −, F, M, C). It's still
sent as `KBD,S` over UART since the core might accept it as a
protocol-level key even without a dedicated physical pin — untested.

### I2C tools

Since the dedicated keypad-expander use of I2C is gone, what's left is a
generic scanner + raw-write tool (`i2c_tools.h/.cpp`, exposed as
`GET /i2c/scan` and `POST /i2c/send` — there's a panel for both in the web
UI's debug section). Useful for confirming the OLED's actual address, or
probing anything else you put on that bus later.

### Status OLED — JMD 1.3" I2C display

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
if your unit turns out to use one of those instead — or run the I2C
scanner above to at least confirm the address matches `0x3C` before
chasing the controller type.

The display shows the same 5 lines, in the same order, as the web UI's
"Status Display" panel — header (link + health), spot temp, gain/zoom/
emissivity, temperature range gear, and grey min/avg/max. If you add or
reorder a field on one side (`display.cpp`'s `update()` or
`renderMiniDisplay()` in `data/index.html`), update the other to match.
There's no direct link-health signal — the "OK"/"DOWN" header is a proxy
based on whether telemetry has come back recently
(`DISPLAY_LINK_STALE_MS` in `config.h`), not a true heartbeat.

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

## Field wiring — what actually reaches the camera

`dali_fields.cpp` maps AppState fields to Dali SET/GET command pairs,
sourced from the RECESSIM wiki's command table — **none of it is verified
against your specific hardware beyond whatever you've tested yourself.**
Every `POST /config` change to a mapped field is sent to the camera
immediately over UART, not just cached.

| Mapped (reaches the camera) | Not mapped (saved here only) |
|---|---|
| gain (`SCO`/`GCO`), brightness (`IBR`/`GBR`), zoom (`SZM`/`GZM`), palette (`SPA`/`GPA`), mirror V+H (`SMR`/`GMR`, one combined bitmask command), emissivity (`SEM`/`GEM`), revise temp (`SRT`/`GRT`), revise distance (`SRD`/`GRD`), humidity (`SHD`/`GHD`), ambient temp (`SET`/`GET`), range gear (`STD`/`GTD`), fire threshold (`SAV`/`GAV`) | enhancement, correctionMode, alarmEnabled — no known command for these three; they persist to NVS and round-trip through presets, they just never touch the camera |

`GET /fields` reports this same set programmatically (`{"gain":{"set":true,"get":true}, ...}`),
and the web UI reads it once on load to badge any "local only" control.

The `fireThreshold` range is a specific unresolved conflict, not a
rounding nitpick: the D8X3C manual states 0–21000 for the hot-spot
threshold, but the wiki's `SAV` table says 0–9999. Neither has been
checked against real hardware — if you confirm one, update the comment in
`dali_fields.cpp` alongside the `AppState` field's range.

## Reading from the camera / presets

- **`POST /sync/read`** — reads every mapped field's current value from
  the camera (one `GET` command at a time, paced by `FIELD_SYNC_STEP_MS`)
  and overwrites the ESP32's cached `AppState`/NVS with what came back.
- **`POST /sync/push`** — the reverse: sends every mapped field's current
  cached value to the camera. Used after loading a preset, or as a
  general "make sure the camera matches what I last set" button.
- **`GET /sync/status`** — progress for whichever job is running
  (`{"active":true,"kind":"read","index":3,"total":12}`); the web UI polls
  this every 400ms while a job is active and disables the sync/backup
  buttons meanwhile.
- **Presets** (`GET/POST/DELETE /presets`) — named snapshots of the full
  `AppState` (mapped fields *and* the three unmapped ones), stored as one
  JSON file per preset under `/presets/` on LittleFS. `POST /presets/load`
  loads a preset into `AppState` immediately, then kicks off a
  `PushAll` job to actually apply it to the camera.
- **`POST /presets/backup`** — the "back up current camera settings" flow:
  runs a full `ReadAll`, then saves the result as the named preset once it
  finishes. This is how you'd capture the camera's factory/current state
  before experimenting.

None of this has a request/response ack at the transport layer (see
`uart_core_link.cpp` — it's still pure time-paced, not response-gated).
Read/push jobs identify which field a response belongs to by the command
name embedded in the reply itself (e.g. `"SCO,161"` → gain), not by
tracking request order — so a dropped response just means that one field
silently keeps its old value for this pass, not a stuck job. There's no
retry within a single sync run; running `/sync/read` again is the retry.

## Other current limitations

- "Alarm mode" (No/Level/Point) is UI-only — there's no backing field in
  `AppState`, so changing it doesn't persist or call the API.
- Comm settings (`BAC` / baud / protocol) are intentionally **not**
  reachable from the web UI or the `/cmd` API — `handleCmd()` rejects
  `BAC` outright, server-side, with no unlock path.
- No live video feed — see the project outline for why (640×480×14-bit at
  25fps is unlikely to be feasible to decode/serve from the ESP32 alone).

## File overview

| File | Purpose |
|---|---|
| `DLD640Controller.ino` | `setup()`/`loop()`, wires everything together |
| `config.h` | Wi-Fi, UART pacing/polling, field-sync/preset/debug tuning |
| `pin_config.h` | GPIO/I2C pin mapping (single hardware path now) |
| `core_link.h` / `core_link_factory.cpp` | `ICoreLink` interface + factory (just `UartCoreLink` now) |
| `uart_core_link.h/.cpp` | UART queue, pacing, TX/RX pump |
| `dali_protocol.h/.cpp` | Frame builder + streaming parser (STX/len/checksum/ETX) |
| `dali_fields.h/.cpp` | AppState field ↔ Dali SET/GET command table, encode/decode, mirror bitmask handling |
| `field_sync.h/.cpp` | Async read-all-from-camera / push-all-to-camera job, stepped across `loop()` |
| `preset_store.h/.cpp` | Named `AppState` snapshots as JSON files on LittleFS |
| `i2c_tools.h/.cpp` | Generic I2C scan + raw write, for the OLED and anything else on the bus |
| `telemetry.h/.cpp` | Round-robin `GTV`/`QYA`/`QYI`/`QYM` poller |
| `display.h/.cpp` | Drives the JMD 1.3" I2C OLED, mirroring the web UI's telemetry panel |
| `app_state.h/.cpp` | Config fields persisted to NVS |
| `web_server.h/.cpp` | HTTP routes + LittleFS static serving |
| `data/index.html` | Web UI — fully wired to the live API, no simulated responses |

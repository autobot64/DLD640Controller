# DLD640 Controller — ESP32 Firmware (Arduino IDE)

Arduino-framework firmware for controlling a Dali D8X3C/D8X3N thermal core
(DLD640/DLD384 sensor) from an ESP32, with a small web UI for the key
remote, config menu, camera read/backup, and presets.

This folder is a normal Arduino IDE sketch: `DLD640Controller.ino` plus its
`.h`/`.cpp` files sit flat in the same directory (Arduino IDE compiles every
source file it finds next to the `.ino` automatically). `data/index.html`
is uploaded separately to LittleFS, not compiled — see step 4 below.

## Build & flash

1. **Board support**: install "esp32 by Espressif Systems" via Boards
   Manager if you haven't already.
2. **Libraries**: install via Library Manager — **ArduinoJson** (Benoit
   Blanchon, v7.x) and **U8g2** (oliver, v2.35.x) for the status OLED.
3. **Board**: **ESP32S3 Dev Module**. Also set: USB CDC On Boot =
   **Enabled**, Flash Size = 16MB, Flash Mode = QIO, PSRAM = **OPI PSRAM**,
   Partition Scheme = any 16MB scheme with a data partition. Getting PSRAM
   mode wrong won't fail to compile — it'll boot-loop or corrupt PSRAM at
   runtime, so it's worth double-checking against your actual `esptool`
   readout rather than assuming.
4. Install the "ESP32 Sketch Data Upload" tool for your IDE version to
   upload `data/index.html` to LittleFS, or the newer
   `arduino-littlefs-upload` plugin on IDE 2.x.

   **What this tool actually is:** compiling and flashing your sketch
   only writes the *program*. `data/index.html` needs to be written
   separately, to a different flash region, as a filesystem image — that's
   what this tool does; there's no way to get the web UI onto the device
   without it.
   - **Arduino IDE 1.8.x**: install the `arduino-esp32fs-plugin` (search
     for it, it's a `.jar` you drop in a `tools/` folder next to your
     sketchbook, then restart the IDE). Afterward, **Tools → ESP32 Sketch
     Data Upload** appears — run it once, and again any time you edit
     `data/index.html`.
   - **Arduino IDE 2.x**: the 1.8.x plugin doesn't work here — install
     `arduino-littlefs-upload` (an IDE extension, not a jar) instead. It
     adds a command in the Command Palette (Cmd/Ctrl+Shift+P): "Upload
     LittleFS to Pico/ESP8266/ESP32".

   Either way, it needs your sketch **closed of any open Serial Monitor**
   and the board connected — same port you'd flash firmware to.

   **A specific gotcha with the 16MB "FATFS" partition scheme:** if you
   picked something like "16M Flash (3MB APP/9.9MB FATFS)", note that
   `LittleFS.begin()` defaults to looking for a partition literally named
   `"spiffs"` — a naming holdover, not an actual filesystem requirement —
   and schemes with "FATFS" in their menu name label their data partition
   `"ffat"` instead, so the default call fails outright with `partition
   "spiffs" could not be found` even though everything else is fine.
   `web_server.cpp`'s mount call already tries both labels for this
   reason, so this is handled — but it's worth knowing why, since it'll
   look like nothing's wrong until you check the boot log.

## Hardware

Single link type: UART to the Dali core. An earlier "bare module + I2C
GPIO-expander keypad" variant was removed — it was never confirmed against
real hardware, and this project only needs one link type. `core_link.h`'s
`ICoreLink` interface is still the extension point if a different link
type is ever worth adding back.

## Pin mapping

Edit `pin_config.h` to match your actual wiring. All pins are
declared unconditionally — no board-variant branching to navigate.

| Signal | ESP32 pin | Core header pin |
|---|---|---|
| UART2 RX (core → ESP32) | GPIO16 | J2 pin 44 (FPGA_TXD) |
| UART2 TX (ESP32 → core) | GPIO17 | J2 pin 45 (FPGA_TXD, labeled "reception" in the manual) |
| Core reset (optional) | — (unused, -1) | only if your backpack exposes one |
| I2C SDA | GPIO0 | — (status OLED + general I2C scanning) |
| I2C SCL | GPIO1 | — |
| Status LED | GPIO2 | most dev boards' onboard LED |

**GPIO0 is this chip's boot-mode strapping pin** — pulled low at
power-on/reset, it forces download mode instead of a normal boot. I2C
idles high via pull-ups, so this is normally fine once the board is
running; if you see intermittent boot failures (only reflashes, won't boot
normally), moving SDA off GPIO0 is the first thing to try. GPIO1 has no
such restriction.

**"S" has no confirmed pin on the D8X3C core itself** — the manual only
lists 5 key pins on the J2 header (KEY1–KEY5 = +, −, F, M, C). Still sent
as `KBD,S` over UART since the core might accept it as a protocol-level
key without a dedicated physical pin — untested.

### I2C tools

`i2c_tools.h/.cpp` (`GET /i2c/scan`, `POST /i2c/send`, with a panel in
the web UI's debug section) — a generic scanner + raw-write tool, useful
for confirming the OLED's actual address or probing anything else you put
on that bus later.

### Status OLED — JMD 1.3" I2C display

**Assumption, not a confirmed spec:** treated as an SH1106-controller
128×64 panel at address `0x3C` — the common pairing for boards sold under
the "1.3 inch I2C OLED" label. If the screen stays blank, check the
constructor at the top of `display.cpp`:
```cpp
static U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(...);
```
Swap in `U8G2_SSD1306_128X64_NONAME_F_HW_I2C` or
`U8G2_SSD1309_128X64_NONAME0_F_HW_I2C` if it turns out to be one of those —
or run the I2C scanner first to at least confirm the address is `0x3C`.

The display shows the same 5 lines, same order, as the web UI's "Status
Display" panel — header (link + health), spot temp, gain/zoom/emissivity,
range gear, grey min/avg/max. Keep `display.cpp`'s `update()` and
`data/index.html`'s `renderMiniDisplay()` in sync if you change either.
The "OK"/"DOWN" header is a proxy based on recent telemetry
(`DISPLAY_LINK_STALE_MS` in `config.h`), not a true heartbeat.

## UART polling / pacing

`config.h` has two related constants — don't confuse them:

- `DALI_MIN_COMMAND_SPACING_MS` (120ms default) — the floor between *any*
  two outgoing frames, whatever triggered them. Enforced once, in the
  queue inside `UartCoreLink`, so nothing can bypass it.
- `TELEMETRY_POLL_INTERVAL_MS` (1000ms default) — how often the telemetry
  poller enqueues its next round-robin status request. Still goes through
  the same queue and spacing floor as everything else.

Neither value is a measured spec — the core's real command turnaround
time isn't published anywhere. Treat both as starting points to tune
against your actual hardware, not verified numbers.

## Field wiring — what actually reaches the camera

`dali_fields.cpp` maps AppState fields to Dali SET/GET command pairs,
sourced from the RECESSIM wiki's command table — **none of it is verified
against your specific hardware beyond whatever you've tested yourself.**
Every `POST /config` change to a mapped field is sent to the camera
immediately over UART, not just cached.

| Mapped (reaches the camera) | Not mapped (saved here only) |
|---|---|
| gain (`SCO`/`GCO`), brightness (`IBR`/`GBR`), zoom (`SZM`/`GZM`), palette (`SPA`/`GPA`), mirror V+H (`SMR`/`GMR`, one combined bitmask), emissivity (`SEM`/`GEM`), revise temp (`SRT`/`GRT`), revise distance (`SRD`/`GRD`), humidity (`SHD`/`GHD`), ambient temp (`SET`/`GET`), range gear (`STD`/`GTD`), fire threshold (`SAV`/`GAV`) | enhancement, correctionMode, alarmEnabled — no known command; persist to NVS and round-trip through presets, never touch the camera |

`GET /fields` reports this same set programmatically; the web UI reads it
once on load to badge any "local only" control.

`fireThreshold`'s range is **0–10000**. That comes from the core's own `SAV`
handler (decoded from the Nios II firmware, see
[`reverse-engineering/PROTOCOL.md`](reverse-engineering/PROTOCOL.md)), which
accepts values below 10001 and answers `0` (invalid) for anything larger.
The manual's 0–21000 and the wiki's 0–9999 are both off. Values saved by older
builds above 10000 are clamped when loaded.

## Reading from the camera / presets

- **`POST /sync/read`** — reads every mapped field from the camera (one
  `GET` at a time, paced by `FIELD_SYNC_STEP_MS`), overwriting cached
  `AppState`/NVS with what came back.
- **`POST /sync/push`** — the reverse: sends every mapped field's current
  cached value to the camera.
- **`GET /sync/status`** — progress for whichever job is active; the web
  UI polls this every 400ms and disables sync/backup buttons meanwhile.
- **Presets** (`GET/POST/DELETE /presets`) — named snapshots of the full
  `AppState` (mapped fields *and* the three unmapped ones), one JSON file
  per preset under `/presets/` on LittleFS. `POST /presets/load` loads a
  preset immediately, then kicks off a `PushAll` job to apply it.
- **`POST /presets/backup`** — runs a full `ReadAll`, then saves the
  result as the named preset once it finishes. Use this to capture the
  camera's current/factory state before experimenting.

None of this has a transport-layer ack (`uart_core_link.cpp` is still
pure time-paced, not response-gated). Jobs identify which field a response
belongs to by the command name in the reply itself (e.g. `"SCO,161"` →
gain), not by request order — a dropped response just leaves that one
field stale for this pass, not a stuck job. Re-running `/sync/read` is the
retry.

## Other current limitations

- "Alarm mode" (No/Level/Point) is UI-only — no backing `AppState` field,
  so changing it doesn't persist or call the API.
- Comm settings (`BAC` / baud / protocol) are intentionally **not**
  reachable from the web UI or the `/cmd` API — `handleCmd()` rejects
  `BAC` outright, server-side, no unlock path.
- No live video feed — see the outline doc for why (640×480×14-bit @
  25fps is unlikely to be feasible to decode/serve from the ESP32).

## File overview

| File | Purpose |
|---|---|
| `DLD640Controller.ino` | `setup()`/`loop()`, wires everything together |
| `config.h` | Wi-Fi, UART pacing/polling, field-sync/preset/debug tuning |
| `pin_config.h` | GPIO/I2C pin mapping (single hardware path) |
| `core_link.h` / `core_link_factory.cpp` | `ICoreLink` interface + factory (just `UartCoreLink` now) |
| `uart_core_link.h/.cpp` | UART queue, pacing, TX/RX pump |
| `dali_protocol.h/.cpp` | Frame builder + streaming parser (STX/len/checksum/ETX) |
| `dali_fields.h/.cpp` | AppState field ↔ Dali command table, encode/decode, mirror bitmask |
| `field_sync.h/.cpp` | Async read-all/push-all job, stepped across `loop()` |
| `preset_store.h/.cpp` | Named `AppState` snapshots as JSON files on LittleFS |
| `i2c_tools.h/.cpp` | Generic I2C scan + raw write |
| `telemetry.h/.cpp` | Round-robin `GTV`/`QYA`/`QYI`/`QYM` poller |
| `display.h/.cpp` | Drives the JMD 1.3" I2C OLED, mirroring the web telemetry panel |
| `app_state.h/.cpp` | Config fields persisted to NVS |
| `web_server.h/.cpp` | HTTP routes + LittleFS static serving |
| `data/index.html` | Web UI — fully wired to the live API |

## Camera firmware reverse-engineering

Notes, dumps and tools for the thermal camera units themselves (FM640-P NAND decode, backpack unit flash images) live in [`reverse-engineering/`](reverse-engineering/README.md).

The serial command protocol seen in the camera firmware is in [`reverse-engineering/PROTOCOL.md`](reverse-engineering/PROTOCOL.md).

# Dali core serial protocol, from the camera firmware

What the two firmware images say about the command protocol between the camera's Linux
host and the Dali thermal core (D8X3 / DLD640). It extends the RECESSIM wiki table that
`dali_protocol.cpp` and `dali_fields.cpp` are built on.

Evidence levels used below:

- **Confirmed** means read directly from disassembly or from the config files.
- **Inferred** means deduced from names or adjacent strings.
- **Unknown** means the command name exists but nothing says what it does.

Sources: `/app/modules/dm60com.so` ("DM60SerialCommunication V0.0.02", host side of the
protocol), `/app/dali.cfg`, `/app/modules/device.so`, `/app/modules/hisi.so`, and the
core's own 16 MiB flash (see [core flash](#the-cores-own-flash-image)). Two firmware
families were compared:

| Image | `version.cfg` | Core link in `dali.cfg` |
|---|---|---|
| FM640-P NAND (rootfs extracted) | model `DM60-W3`, sw `V1.01.04-R2_200826` | `[UART2]` `/dev/ttyAMA2`, **38400** baud, enabled |
| Backpack 256 image (JFFS2 at `0x400000`, extracted) | model `D8X3NT`, sw `V1.01.03_200303` | `[UART1]` `/dev/ttyAMA1` **9600** (used by `IPCCOM`); `[UART2]` 38400 is `ENABLE = NO`, so on this build `dm60com` is probably not the active core link |

Both ship the same `dm60com.so` command set; the backpack build has 32 extra commands (see below).
The repo's `DALI_UART_BAUD 38400` matches the FM640-P config.

## Framing (confirmed, `DM60MakePacket`)

```
0x02  LEN_LO  LEN_HI  payload...  SUM8  0x03
```

- `LEN` is the payload length, little-endian 16 bit.
- `SUM8` is the sum of the payload bytes, truncated to 8 bits. The sum covers only the payload, not STX/LEN.
- The payload is ASCII: a 3-letter command, then `,` separated fields, with a trailing comma
  (`sprintf("%s,")` followed by `"%d,"` per argument, in `dm60com_send_cmd`).
- The parser reports `DALI_STX error [%02X]` / `DALI_ETX` on bad framing, so the receive side
  also checks the 0x02/0x03 delimiters.

This matches `DaliProtocol::buildFrame` in the repo exactly.

Serial settings: `dm60com` reads `BAUDRATE` from `[UART2]` of `dali.cfg`. If the value is not a
valid rate it logs `baudrate[%d] is wrong, set to 115200` and falls back to 115200. It also has a
`try baudrate[%d]` loop while checking status (`DM60COM_GET_STATUS`), so the host can probe the
rate. Which rates it tries was not decoded.

### Reply and special payload shapes

| Pattern | Meaning |
|---|---|
| `CMD,v1,v2,...,` | Normal request/response; the reply echoes the command name (as the repo already relies on). |
| `%.3s,E,` | Error reply: the 3-letter command, then `E`. Built by the host in `dm60com_proc_loop` for failed requests (inferred). |
| `... ,S,0,` | Used by `MTC`, `TTH`, `UFP`, `UFD`, `MTG`: `S` looks like "set" and `0` like an index. |
| `... ,U,...` | Used by `BAB`, `MTC` replies, `U,%d,%d,`: the code checks "cmd=%c ... need be 'U'", so `U` marks a reply/update frame. Inferred. |

## Command inventory

Names are the 3-letter strings found in `dm60com.so` (70 in the FM640-P build, 101 in the
backpack build). "Cfg key" is the `dali.cfg` entry the host keeps in sync with that command
(confirmed from the string adjacent to the command in the send path, or from
`dm60com_para_sync_update(cmd, key)` calls on the receive path).

### Imaging, confirmed against `dali.cfg`

Only commands whose 3-letter string exists in `dm60com.so` are listed. The host does not
send every Get/Set pair the RECESSIM wiki lists: for example `GCO`, `GBR`, `GMR`, `SZM`, `GZM`,
`SPA`, `GPA` do **not** occur in either firmware's host library. The core may still accept them;
this firmware just never sends them.

| Set | Get (if the host sends it) | Cfg key (section) | Notes |
|---|---|---|---|
| `SCO` | none seen | `GAIN` (DEVICE), range 0-100 | in the repo already |
| `IBR` | none seen | `BRIGHTNESS` (DEVICE), range 0-100 | in the repo already |
| `SEH` | none seen | `ENHANCE` (DEVICE), 0-255 | the repo marks "enhancement" as unmapped; this is the likely command |
| `SEM` | `GEM` | `FPara100` (DMCONFIG), emissivity x100 | in the repo already |
| `SRT` | `GRT` | `ReviseTemp100` (DMCONFIG) | `GRT` replies are synced into this key |
| `SRD` | `GRD` | `AimDistance` (DMCONFIG) | `GRD` replies are synced |
| `SHD` | `GHD` | `AimHimidity` (DMCONFIG) | `GHD` replies are synced |
| `SET` | `GET` | `SurroundTemp` (DMCONFIG) | ambient temperature, synced |
| `STD` | `GTD` | `MeasureTempClass` (DMCONFIG) | range gear, synced |
| `SMR` | none seen | `Mirror` / `Flip` (DEVICE) | `dm60com_set_mirror`, logged as `COM, cmd=SMR,%d` |
| `HTH` | none seen | `HTH` (DEVICE), 0-100, and `DMCOLORRULE.RuleId` | colour-rule / threshold setting; exact meaning inferred |
| `SVA` | none seen | `ImageMode` (`Auto` / `Manual`) | inferred from the strings around it |

### Other commands seen in the host code

Meaning is *inferred* from the config key or format string nearby; the argument layout was
not fully decoded.

| Command | What it likely does |
|---|---|
| `GTV` | Telemetry request. The host sends `GTV,1,` plus enable flags, and also the literal `GTV,1,3,10,`. The reply is printed as `[GTV]: %02X %02X ...`. The repo already polls this. |
| `QYA` `QYI` `QYM` | Max / min / average temperature queries. The host log lines read `max=%d`, `min=%d`, `avg=%d`. |
| `STV` | Companion to `GTV`; sent right after `dm60com_send_gtv` has built a `GTV` packet. |
| `KBD,%c` | Key press (`+ - F M C S`...). In the repo already. |
| `SDT,YYYY-MM-DD hh:mm:ss,` | What the host sends as "set date and time" (`%04d-%02d-%02d %02d:%02d:%02d`). **The D8X3 core does not take this**: its `SDT` handler accepts only `0` or `1` (show temperature in the OSD), as the RECESSIM wiki also says. |
| `IPP,a.b.c.d,mask,gw,dns,9989,9998,` | Network settings pushed to the core: IP, netmask, gateway, DNS (each `%03d.%03d.%03d.%03d`), then ports 9989 and 9998. Defaults in the code: 192.168.1.102, 255.255.255.0, 192.168.1.1, 192.168.0.1. |
| `MAC,xx:xx:xx:xx:xx:xx` | Set MAC address (default `00:60:A9:10:00:01`). |
| `SSP` | **Not accepted by the D8X3 core** (see the cross-check section). General "set parameter" command, selector given by the arguments. The host calls it for alarm colour, alarm enable and alarm temperature per `DMPOINT%d`, `ISOTHERM%d`, `AreaType`, `TempDisplay`, image mode (`Auto`/`Manual`) and the language (`Ch`) in `SYSTEM`. Log lines: `ALARMCOLOR packet:%d,%d,%d`, `ALARMENABLE packet:%d,%d,%d`, `ALARMTEMP packet:%d,%d,%d`. |
| `SMP` | Measurement object (point, line, area) geometry, from `DMPOINT%d`/`DMLINE0`/`DMAREA%d` (`StartX/StartY/EndX/EndY/AnchorX/AnchorY`, `LineType` `Hori/Vert/Slash`, `Mode` `High/Low/Avg`). |
| `STS` | Temperature display on/off (`TempDisplay`). |
| `SCP` `CCP` | `SCP,%d,` sets a preset; `CCP` calls a preset (`DMCPRESET%d` with `Pos`). |
| `SAG` | Unknown; sent on message `0xb20094`. |
| `SVL` `SVU` `SVD` | Unknown; they sit next to the image-mode handling (`SVA`). |
| `SNU` `GNU` | Probably shutter / NUC (the `Shutter` key is handled just before `SNU`). `GNU` is read back during status sync. |
| `BPT` `GMM` `GTT` `GSS` `GCS` `GFV` `GFZ` `GSI` `GSP` | Status and measurement queries: bad-point table, gray info (`GCS`, `GrayInfo`), freeze status (`GFZ`, `FRZ`, `LIV`), `GFV` returns a gray value (log: `GFV, gray=%d`), `GSP,21` / `GSI,1` system parameter and info. |
| `SPF` `APF` `CAL` `SWP` `SSM` `SDC` `STT` `MEH` `YTC` `MTC` `MTD` `MTG` `TTH` `UFD` `UFP` `BAB` `HTH` `MSV` `DNS` | Calibration, update and misc. Names only; arguments partly visible (`MTC,S,0,`, `TTH,S,0,`, `UFP,S,0,%d,`, `UFD,S,0,%d,`, `BAB,U,`, `MTG,S,`). |

### Commands only in the backpack (D8X3NT) build

`AVS` (start/stop, logged as `AVS start` / `AVS stop`), `SMS` `GMS`, `SCP` `GCP`,
`SCT` `GCT`, `SCE` `GCE`, `SCB` `GCB`, `SLR` `GLR`, `SLG` `GLG`, `SMV` `GMV`,
`CBT` `CBS` `CBD`, `LRE` `LRS` `LRD`, `GAB` `GAR`, `GPT` `PTS`, `GRP` `SRP`,
`DRC`, `SCX` `SCY` (take `+1` or `-1`). The `LR*` group is probably laser range finder
control, `SCX/SCY` moves a cursor, and the rest looks like pointing, GPS and compass data. This build
also handles the same unit's laser, motor focus and GPS in `device.so`. Treat all of these as
**unknown** until tested on a D8X3NT.

### Host-internal message IDs

`dm60com_send_loop` is a `switch` over internal message IDs `0x00b2xxxx` and `0x0081xxxx` sent by
the web UI, GUI and ONVIF modules. Examples from `tools/dm60_cases.py`:

| ID | Command | ID | Command |
|---|---|---|---|
| `0xb20097` | `SCO` (gain) | `0xb20099` | `SEH` (enhance) |
| `0xb20013` / `0x810017` | `SRD` | `0xb20014` | `SHD` |
| `0xb20033` | `SEM` | `0xb20072` | `STS` |
| `0xb20117` | `SCP` | `0xb20094` | `SAG` |
| `0xb2010f` / `0xb20110` | `SVL` / `SVU` | `0xb20114` | `LIV` |
| `0xb2030f` | `GTT` | `0xb20081` | `BPT` |
| `0xb20082` | `GMM` | `0xb2030d` | `MTC` |
| `0xb2030b` | `YTC` | `0xb20106` | `SPF` |
| `0xb2009c` / `0xb20310` | `TTH` | `0xb2031a` | `BAB` |
| `0xb20302` / `0xb20304` | `UFP` | `0xb20308` | `MEH/SDT` group (bulk sync of `GTD GET GEM GRT`) |

## What the core does with a command

The core's own firmware (see below) also prints these reply formats, which tells us the
shape of its answers:

```
ABS,%d,                 ATP,%d,%d,%d,          BPM,0,  BPM,1,
AGP,%d,%d,%d,%d,%d,     PWI,0,  PWI,1,         AVS,0,  AVS,1,
```

The core also knows three serial **protocols** selectable in its menu: `Pelco-D`, `Pelco-P` and `Dali`,
plus presets `DL8XX`, `HM`, `MJ32`, `803`, `MJ54` (probably other host families).

## The visible camera

There is **no serial protocol for the visible camera**. In this design the visible-light sensor
is wired straight to the HiSilicon Hi3519V101 and is driven through the vendor SDK:

- Sensor driver modules and register tables for IMX415, IMX290, IMX274 and others are inside
  `hisi.so`; the sensor is configured over the SoC's I2C or SPI, not over the core UART.
- Everything the user can set is in `dali.cfg` `[CCD]`: `WDR`, `Compensation`, `Bright`,
  `Contrast`, `Saturation`, `Hue`. These go to the ISP through the HiSilicon MPI calls (`HI_MPI_ISP_*`).
- Video comes out as H.264/H.265 streams (`[VENC0]` 640x480 25 fps CBR, `[VENC1]` 1920x1080 5 fps VBR).
- Fusion with the thermal image is done on the SoC (`[AJUST]` holds the IR/visible alignment points
  `IPCPos1X..DMPos2Y`, and `[FACE_AI]` the Sunrise-based face tracking).

So there are no Dali commands to port for the visible camera; they would be ISP register or
MPI calls on the Hi3519, outside what this ESP32 controller can reach.

Two other control paths exist on the same host:

- **SD16 / DM10 path**, in `device.so`: another IR module family is selectable with `[SD16] ENABLE`.
  It uses a binary protocol with `0xAA 0x55` markers and a CCITT-16 CRC (`ccitt16`, `make_packet`,
  `cmd_dtx`, `cmd_update` with `/tmp/DM10_APP.BIN`, `DetectorParam.bin`, `DeadPixels.bin`,
  `lut1.bin`, `lut2.bin`, `CalibrationTem.bin`). When it is enabled, `dm60com` logs
  `Current IR is SD16 !!!` and skips Dali commands. It is a different thermal core, so none of the Dali
  commands apply to it.
- **Raw thermal frames**: `hisi.so` reads a frame stream over SPI (`SPI_FRAME_HEADER`, `spi_ir_start`,
  `spi_recv_loop`) or a parallel VI port (`[IPCAMERA]` 640x480, raw 50 fps, temperature 25 fps).
  The frame format was not decoded.

## The core's own flash image

`backpack/128thermalcam.bin` (16 MiB) is the Dali core's SPI configuration flash, not backpack Linux.
A walk of the image (file offsets):

| Offset | Content |
|---|---|
| `0x000000`-`0x07ffdf` | FPGA configuration bitstream (a **Cyclone IV**, per the RECESSIM wiki): starts with 32 bytes of `0xFF`, then high-entropy data with repeated 4-byte patterns and a zero tail. About 4 Mbit by size (EP4CE15 class; the exact part is not confirmed). The flash itself is a Winbond 25Q128JV per the wiki. |
| `0x07ffe0`-`0x166xxx` | **Nios II** software for the soft CPU inside the FPGA. Instruction words sit at byte offset 1 mod 4. Opcode histogram at that alignment: `0x3a` (R-type) 20 %, `0x04` addi 18 %, `0x17` ldw 14 %, `0x15` stw 9 %. |
| `0x10ed00`-`0x111000` | Read-only data of that software: Altera HAL (`/dev/epcs_controller`, `/dev/jtag_uart`, `/dev/uart`, `/mnt/host`), **uC/OS-II** (`uC/OS-II Idle`, `uC/OS-II Stat`), `ID_*` OSD resource names, `FPA:DLD640`, `FPA:DLD641`, `FPA:DLD384`, `FPA:DLD384-6`, `FPA:DLC384`, `Prj:D843/D843T/D843C`, `Soft:v2.01.01`, `Logic:v%d.%02d.%02d`, `ImgLib:v..`, `MTLib:v..`. |
| `0x156000`-`0x166400` | OSD menu strings (gain, enhance, alarm, vtemp, avoid-burn...) and `ID_*` menu tokens. |
| `0x166400`-`0x1fffff` | `0xFF` (erased). |
| `0x200000` | **Device settings** (per the wiki): gain, brightness, palette, emissivity, mirror and so on, one field per setter, at the offsets listed in the wiki. Read and written at startup, when the OSD closes, and by `MSV`. |
| `0x280000`-`0x310000` | **Flat-field correction map** (16-bit values around `0x1a00`-`0x1d00`), per the wiki. |
| `0x4c0000`-`0x550000`, `0x580000`-`0x610000` | **Bad-pixel correction map** at `0x4c0000` per the wiki; the data at `0x580000` is byte-identical to it in this dump. I read these first as temperature tables, which was wrong. |
| `0x740000`, `0x800000`, `0x8c0000` | `GUIX` font/glyph resource blocks. |
| `0x7c0000`, `0x880000`, `0x940000` | UTF-8 text resource blocks (`ID_TEXT_BEGIN=BEGIN` ...), the language strings. |
| `0xe80000` | Small config record. |
| `0xec0000` | 1-bit BMP (64x60). |
| `0xf40000` | `3DTM` block: float temperature-measurement calibration data. |
| `0xf80000` | `BPRP` block: bad-pixel table, with the detector name `DLD640 P2013B-18`. |
| `0xfcb01f` | last non-`0xFF` byte. |

So the core is an FPGA with an embedded Nios II / uC/OS-II controller, and it is the Nios code
that parses the `STX LEN payload SUM ETX` frames.

## Core-side command table (decoded from the Nios II code)

The command strings are not stored as text. The dispatcher (around `0x10033990`..`0x100345c0`)
compares the first four payload bytes, `XYZ,`, as a big-endian 32-bit word (for example `GAB,` =
`0x4741422C`) in a binary-search tree. Each match jumps to a small stub (`0x100340e8`..`0x100345b8`)
that calls the real handler. This was recovered with the small disassembler `tools/nios2dis.py` and
`tools/nios2_handlers.py`; the full result, with handler addresses, is in `core_handlers.json`.

Addresses are virtual: `va = file_offset + 0x0FF8011B` (code linked near `0x10000000`, stack `0x14000000`).

**The core accepts 118 commands.** That includes every pair the repo uses (`SCO`/`GCO`, `IBR`/`GBR`,
`SZM`/`GZM`, `SPA`/`GPA`, `SMR`/`GMR`, `SEM`/`GEM`, `SRT`/`GRT`, `SRD`/`GRD`, `SHD`/`GHD`, `SET`/`GET`,
`STD`/`GTD`, `SAV`/`GAV`), even though the Linux host never sends some of them. It also shows that
most backpack-only host commands exist in the core (all but `AVS` and `PTS`, which are reply-only per the wiki), so those extra names are core features, not host features.

All 118: `ALD API ASN ASV CBD CBM CBP CBS CBT CCM DBP DPI DRC GAB GAC GAG GAH GAN GAR GAS GAT GAV GBR GCB GCE
GCM GCO GCP GCS GCT GDT GEH GEM GET GFV GIT GLG GLR GME GMR GMS GMV GNU GPA GPC GPI GPM GPT GRD GRP GRT GSM
GTA GTC GTD GTI GTM GTS GTT GTV GVB GVC GWP GZM IBR INT KBD LRD LRE LRS MSV MTC MTD QYA QYI QYM SAC SAG SAH
SAS SAT SAV SCB SCE SCO SCP SCT SCX SCY SDT SEH SEM SET SHD SLG SLR SMC SMR SMS SMV SNU SOT SPA SRD SRP SRT
SSM STD STS STT SVB SVC SVF SVS SWP SZM VTP`

### Setter argument limits

Read from the range compares in each handler, so they are what the core accepts, not what the
manual says. The handlers parse up to three or four digits after `CMD,` up to the next comma.
Treat a value outside the range as rejected. "Inferred" means the compare constants were read but
not every code path was traced.

| Command | Accepted argument | Maps to |
|---|---|---|
| `SCO` | 0-255 | gain |
| `IBR` | 0-255 | brightness |
| `SEM` | 0-100 | emissivity x100 |
| `SHD` | 0-100 | humidity % |
| `SET` | -40 to 60 | ambient temperature, degrees C |
| `SRT` | -100 to 100 | revise temperature, x10 degrees C |
| `SRD` | 0-5000 | revise distance, x100 m |
| `SAV` | 0-10000 | **fire threshold**: the handler rejects values of 10001 and above. That favours **0-10000** over both the manual (0-21000) and the wiki (0-9999), at least for this firmware |
| `SPA` | 0-12 | palette (13 palettes) |
| `SZM` | 1-4 (a single digit) | zoom |
| `SMR` | 0-3 | mirror bitmask |
| `STD` `STS` `SEH` `SWP` `SNU` `SOT` `SMS` `SMV` `DRC` | a single digit, `0` or `1` | on/off flags |
| `SCX` `SCY` | `+1` or `-1` | cursor step |
| `VTP` | 400-4000 | inferred |
| `SCP` | 5-60 | inferred |
| `SCT` | 0-500 | inferred |
| `SLR` | 0-9 | inferred |
| `SLG` | -500 to 500 | inferred |
| `SRP` | two values, each 0-2 | inferred |

The remaining setters (`SAC SAH SAT SCB SCE SDT SSM STT SVB SVC SVF SVS CBM CBP ...`) were not reduced to
a single clean range.

### Replies

A successful setter writes `,1,` into the reply; an out-of-range or bad argument writes `,0,`. The RECESSIM wiki adds a third value: `2` means the command itself is not valid. This is
read from the `SCO` handler: it copies up to 3 characters, calls `atoi`, rejects values of 256 and
above, and patches bytes 6-8 of the reply buffer. I did not check the other handlers one by one.
The repo's response matching by command name is consistent with this.

## FPGA tooling

- **Bitstream to netlist** for Cyclone III/IV: no open-source tool does this. Yosys/nextpnr support
  iCE40, ECP5, Gowin and Xilinx 7-series (through prjxray), and `Mistral` covers **Cyclone V** only.
  The bitstream format of Cyclone III/IV is undocumented. What can be done is carving out the data
  (memory init contents, the Nios II program) and re-deriving behaviour from the software, which is
  what this document does.
- **Nios II software**: Ghidra 12.2 has **no Nios II processor module**; an earlier version of this
  note said it did, which was wrong. `tools/nios2dis.py` is a small hand-written Nios II
  disassembler instead. It decodes the code cleanly (reset code, stack at `0x14000000`, BSS clear,
  handler prologues). Real decompilation would need a third-party Nios II SLEIGH module.

## Cross-check with the RECESSIM wiki

**Which unit is which.** The RECESSIM page describes the **type 1** camera (the backpack unit: a Dali D8X3N core with a
stacked glue board on its back). The core flash dump (`128thermalcam.bin`), the core command table and the flash map
in this document are therefore **type 1**. The **type 2** camera (FM640-P with the Sunrise daughterboard) is the one
whose Linux NAND was decoded; its own thermal core was **not** dumped, so its core firmware is unknown. The 32
host commands that the type 1 core does not accept (listed below) are the candidates to try on a type 2 core.
The Linux-side findings (login, update path, `upgrade` service) are from the type 2 NAND and were checked against it.

Compared against [Dali D8X3N Thermal Camera](https://wiki.recessim.com/view/Dali_D8X3N_Thermal_Camera)
(revision of 29 September 2026). The wiki's command list came from brute-forcing `AAA`..`ZZZ` on the UART plus
strings from `dm60com.so`; this document's core table came from the Nios II code, so the two are independent.

**Agrees**

- Framing, 38400 baud default, `/dev/ttyAMA2`, `KBD,C` as the shutter calibration key.
- Reply value `0` = invalid or out-of-range parameters, `1` = OK, `2` = invalid command.
- Flash map: Cyclone IV bitstream at 0, settings `0x200000`, flat-field `0x280000`, bad pixels `0x4C0000`,
  GUIX at `0x740000`/`0x800000`/`0x8C0000`, `BPRP` at `0xF80000`, `3DTM` at `0xF40000`, crosshair BMP at `0xEC0000`.
- Ranges the wiki lists match the handler checks: `SCO` 0-255, `IBR` 0-255, `SMR` 0-3, `SRT` -100..100,
  `SEM` 0-100, `SHD` 0-100, `SZM` 1-4, `SCT` 1-500, `SCP` 5-60, `SLG` -500..500, `VTP` 400-4000.
- The command names the wiki marks "unknown" (`STS STT SAC SAH SAS SAT GAC GAH GAS GAT GPC GPI GPM GTA GTC GTI GTM GTS GTT GME`)
  are all real core commands (handler addresses in `core_handlers.json`).

**Differences and additions**

- **Host-only commands.** 32 names that `dm60com.so` sends are *not in this core's command table*:
  `APF AVS BAB BPT CAL CCP FRZ GFZ GMM GSI GSP GSS HTH IPP LIV MAC MEH MTG PTS SDC SMP SPF SSP STV SVA SVD SVL SVU TTH UFD UFP YTC`.
  This matches the wiki's "unconfirmed and non working (from dm60comm.so)" list. They belong to a different
  core generation (the FM640-P's own core is not in these dumps), so do not expect them to work on a D8X3N.
  `MEH` is the one the wiki lists as working ("turn off indication info"); it was not found in the core table
  I extracted, so it may be handled elsewhere or differ by firmware version.
- **`SDT`**: the core takes `0`/`1` (show temperature), not a date and time.
- **`SAV` range.** The wiki says 0-9999 (and the repo follows it). The handler accepts values below 10001, so
  10000 is accepted by this firmware. The manual's 0-21000 is not what the code checks.
- **`SPA`**: wiki says "0-10?"; the code accepts 0-12.
- **`SRP`**: the wiki gives x 0-639, y 0-479; the handler I read bounds two values to 0-2, which looks like a
  sub-mode selector, not the coordinates. Treat the coordinate range as unverified.
- **Flash**: the wiki's settings offsets (`SAG` at `0x0`, `SCO` at `0xA2`, `SEM` at `0xF8`...) are relative to
  `0x200000`; with this dump they can be checked directly against `backpack_128thermalcam.bin`.
- The wiki's `GTV` format (`1,3,10`: enable, type, count) matches what the host sends.

# Thermal camera firmware reverse-engineering notes

Findings from dumping and decoding the flash of the thermal camera units this
controller talks to (2026-12-08). Nothing here is needed to build the ESP32
firmware; it is reference material for the cameras themselves.

Two units were dumped:

| Unit | What it is | Flash dumped |
|---|---|---|
| **FM640-P** (small), "type 2" | Main board `DL-0-212-A-1.2` (HiSilicon Hi3519V101, SK hynix DDR3, Winbond `25N01G…` 1 Gbit SPI NAND) plus a **Horizon Sunrise** AI daughterboard (`IPC V02`, 18-03-22) on connector J11 | 1 Gbit SPI NAND |
| **Larger unit with "backpack"**, "type 1" | Separate design, no Sunrise chip | 16 MiB and 32 MiB images (no spare area) |

Part markings were read from photos, so treat exact part numbers as approximate.

## Files

```
reverse-engineering/
  dumps/
    SHA256SUMS.txt                       checksums of the *uncompressed* images
    fm640p-nand/fm640p_nand_raw_2112.bin.xz     original physical dump, 65536 x (2048+64) B
    fm640p-nand/fm640p_nand_data_128MiB.bin.xz  ECC-checked, de-interleaved 128 MiB data image
    backpack/backpack_128thermalcam.bin.xz      16 MiB
    backpack/backpack_256thermalcam.bin.xz      32 MiB
  tools/
    nand_decode.py      verify/correct BCH ECC and de-interleave a raw FM640-P NAND dump
    yaffs_extract.py    extract the YAFFS2 rootfs
    jffs2_extract.py    extract the little-endian JFFS2 on the backpack 256 image (offset 0x400000)
    armdis.py           ARM function disassembler for the camera's .so files (resolves strings and PLT calls)
    dm60_cases.py       trace the message-id switch inside dm60com.so
    nios2dis.py         Nios II disassembler for the core flash image
    nios2_handlers.py   list the core's command handlers and argument ranges
  core_handlers.json    output of nios2_handlers.py (118 core commands)
  PROTOCOL.md           Dali core serial protocol as used by the camera firmware, the core's flash map
```

Decompress with `xz -d`, or `python -c "import lzma,sys; ..."`.

### Which FM640-P dump to use

Six files were read, but they are only three distinct images, each read twice:

| Reader | Files | Verdict |
|---|---|---|
| snandr, raw (data+spare) | `dump_raw.bin`, `dump_raw2.bin` | **Good.** All 81,203 non-erased sectors pass ECC with 0 errors. This is the file stored here. |
| Neoprogrammer, raw | `dump_raw3neoprogrammer.bin`, `dump_raw4neoprogrammer.bin` | Has real bit errors in 53,245 sectors (1 to 6 bits each). After BCH correction it is identical to the snandr image. Not stored. |
| "clean" (spare stripped) | `dump_clean.bin`, `dump_clean3neoprogrammer.bin` | **Invalid.** Stripped with the wrong page layout (see below). Not stored. |

An earlier assumption that the two raw readers disagreed because one "misread a 0 or 1" was
only half right: the Neoprogrammer image does have bit errors, but the snandr image was
already correct. The kernel CRC kept failing because of the page layout, not bit errors.

## NAND page layout and ECC (important)

The Hi3519 flash controller stores its ECC **inside** the 2112-byte page, so "first 2048
bytes = data" is wrong. It splices 14 parity bytes into the data and drops the last 14
data bytes of every page.

Scheme: BCH, t=8 (8 bits per 1 KiB), 14 parity bytes, primitive polynomial `0x4443`.
Message and parity are stored bit-inverted and the bit order is swapped
(bchlib: `BCH(8, prim_poly=0x4443, swap_bits=True)` run on the inverted message,
parity compared against the inverted parity bytes).

Offsets inside one raw 2112-byte page:

| | message | parity |
|---|---|---|
| sector 0 | `raw[0:1040]` | `raw[1040:1054]` |
| sector 1 | `raw[1054:2048] + raw[2050:2064] + raw[2048:2050] + raw[2078:2108]` | `raw[2064:2078]` |

`raw[2108:2112]` is unprotected.

- Logical data (2048 B) = `raw[0:1040] + raw[1054:2048] + raw[2050:2064]`
- Logical OOB (32 B) = `raw[2048:2050] + raw[2078:2108]`; YAFFS2 packed tags start at `raw[2078]`
  (seq, obj_id, chunk_id, n_bytes, 4 bytes each).
- Pages 0 and 1: the first 32 bytes (U-Boot vectors) are stored bit-inverted on flash.

Check: the uImage payload CRC at `0x100000` of the data image is `0x0EC547B8` as expected.

```
pip install numpy bchlib
python tools/nand_decode.py fm640p_nand_raw_2112.bin data.bin          # verify only
python tools/nand_decode.py neoprogrammer_raw.bin data.bin --correct   # fix a noisy read
python tools/nand_decode.py fm640p_nand_raw_2112.bin data.bin logical.bin   # also write the logical image
```

## What is on the FM640-P NAND

U-Boot 2010.06 (Nov 30 2016), HiSilicon `hinand`, environment visible in the data image:

```
bootargs=mem=128M console=ttyAMA0,115200 root=/dev/mtdblock2 rw rootfstype=yaffs2
         mtdparts=hinand:1M(boot),4M(kernel),112M(rootfs)
bootcmd=nand read 0x82000000 100000 400000; bootm 0x82000000
```

- boot: 0 to 1 MiB; kernel: uImage `Linux-3.18.20` at 1 MiB (3,121,966 bytes, load/entry 0x80008000);
  rootfs: **YAFFS2** from 5 MiB (page 2560). That is why squashfs/JFFS2/UBI scans found nothing.
- Extract: `python tools/yaffs_extract.py <logical dump: 2048 data + 64 spare per page> outdir`.
  The logical form is the data above followed by the original 64-byte spare, which is the layout the extractor
  expects (tags at spare offset 30). Result: 848 files, 34 directories, 4 symlinks, no missing chunks.
- Device identity from `/app/version.cfg`: model `DM60-W3`, sw `V1.01.04-R2_200826`, manufacturer ICI.
- SoC: Hi3519V101 (`/ko/hi3519v101_*.ko`). BusyBox userland. App under `/app`: modules for RTSP, ONVIF, web UI,
  SQLite event log, a DALI server (`daliServer`, `dali.cfg`), GUI, plus `libface_module.so` and `libbif_interface.so`.

### Sunrise AI chip: how Linux uses it

Static analysis only (strings and symbols); nothing was run on hardware.

**Bring-up** (`/app/app.sh`, `run_sunrise`):
1. Power on via GPIO (`gpio write 12 6 1`), then pulse reset on GPIO group 3 pin 2 (low 1 s, high 1 s).
2. `insmod /ko/extdrv/bif.ko` with `bif_spi_bus_num=1 bif_spi_csn=0`, IRQ on GPIO 13.6, reset on GPIO 3.2.
   `bif.ko` ("pangu" BIF driver, `bif_hi_spidev.c` / `bif_core.c`) is a SPI master driver for the chip. It adds an
   IRQ handler, reset helpers and a **netlink** socket to userspace.
3. `himm 0x1100d200 0x01000000` (pinmux/GPIO register poke), then `/update/sunrise.sh` if present (it is not).

**Userspace stack**
- `libbif_interface.so`: SPI transport (`SPI_TransmitReceive`, register and DDR read/write on the Sunrise side:
  `BIF_indirect_*`, `BIF_introduce_*`, `read/write_pangu_ddr`, `transfer_file2ddr`), plus `bif_video_*`
  (init, config, start, stop, get_cap, get_version, vision_critical_cfg) and result getters
  (`bif_vision_get_skel_result`, `..._feature_result`, `..._track_result`).
- `libface_module.so`: thin wrapper (`face_module_create/config/start/stop/get_cap/set_cb/send_pic_data/
  notify_recogn_success`). The capability list ("sunrise fw no support face track / pose / age / sex / 3d-pose /
  occlusion / landmark / clarity / faceliving / snap / feature / head track") shows what the firmware can do.
- `/app/modules/hisi.so` (`sunrise_init` / `sunrise_deinit` / `sunrise_para_get` / `sunrise_para_update`) drives it.
  It logs `firmware=%s, model=%s, sdk=%s`, creates the face module, reads capabilities, configures and starts it.
  Callback `sunrise_smart_callback` gets track/snap/feature results, which feed `face_detect_loop`,
  `face_temp_update` and `ir_draw_face_with_temp`. Faces from the visible camera are matched to the IR image and the
  thermal temperature of the face region is taken. Results go to the event module as `FACE_DETECT` and are drawn
  as overlays.
- `libware_module.so`: face "warehouse" (SQLite `warehouse.db`, `ware_param.bin`, record add/delete, match
  threshold). It is the local face library and is part of the Hobot (Horizon) SDK; it is not Sunrise firmware.
- Config: `dali.cfg` `[FACE_AI]` (`FeatureEnable`, `TrackWidth/Height`, `Yaw`) and `[CUSTOM] FACE_DETECT = No`
  (face detect is disabled in the shipped config; `CLIENT_MT = Yes` also makes the code ignore face detect).

**Where the Sunrise firmware comes from**
- It is not in the NAND rootfs. The host never boots the chip from the rootfs; the chip is flashed by the host in a
  separate **AI update** step and then keeps the firmware itself (the chip's own flash).
- Web CGI `cgi-bin/data` has `update_firmware` and `update_face_table`; the face upload must be named `*.bin` and is
  saved as `/tmp/face.bin`. `hisi.so:sunrise_face_fw_update` then runs `update_init`, `update_setup` and
  `update_process` from `libupdate_module.so`, with progress printed as `AI Update: [n%]`. It writes `/tmp/bootinfo.json`
  and finally `touch /tmp/ai_fw_update_finish`.
- `libupdate_module.so` reads `bootinfo.json` which lists parts: `part_uboot`, `part_nuttx`, `part_vtest`,
  `part_model`, `part_other`. It sends each over BIF (`package_send_file`, writes to Sunrise DDR addresses, then the
  CP, the on-chip ARM core, acknowledges). So the Sunrise firmware looks like a **NuttX** RTOS with its own U-Boot
  and a model partition, shipped as a `face.bin` package that is not part of this dump.
- `sunrise_face_table_update` is a separate path and loads a face table (`face_table_load_by_file`).

**Not found:** a `face.bin` / Sunrise firmware package. The next places to look are the vendor firmware download
for the camera (`DM60.FIR` is the main upgrade name), an SD card update, and a read of the Sunrise board's own flash
if it has one (this needs the part marking from the daughterboard photos).

## Backpack unit dumps

- `backpack_256thermalcam.bin` (32 MiB): ARM vector table at 0, a U-Boot image header at `0x100000` (Linux 3.4.35),
  and a **little-endian JFFS2** at `0x400000`. `tools/jffs2_extract.py` extracts it: 1,321 directory entries, with
  6 inode nodes using LZO compression skipped. `jefferson` found nothing here, because it expects big-endian.
  The tree is the same `/app` layout as the FM640-P, with `version.cfg` `model=D8X3NT`,
  `sw_version=V1.01.03_200303`, `manufacture=IR_TECHNOLOGY`. `dm60com.so` has 101 command strings
  (FM640-P: 70).
- `backpack_128thermalcam.bin` (16 MiB): **not Linux**. It is the thermal core's own SPI flash: FPGA
  bitstream, Nios II + uC/OS-II software, calibration tables and OSD resources. The flash map is in
  [PROTOCOL.md](PROTOCOL.md#the-cores-own-flash-image).
- A third file, `128thermalcam_NTSC.bin` (16 MiB, from Downloads), is the **same core firmware**: it differs from
  `backpack_128thermalcam.bin` in only 17 bytes, all inside a small table at `0x85cf9`-`0x85e19` (probably video timing,
  going by the file name; not verified). It is not stored here because its provenance is unclear.
- There is **no dump of the type 2 thermal core** locally: `withflash/` is the type 2 Linux NAND only, and both 16 MiB
  core images are type 1.
- Sizes (16/32 MiB, no spare) suggest SPI NOR; that is an inference, not verified.

## FPGA

The 16 MiB core flash holds the FPGA configuration at offset 0 (Cyclone III/IV class, about 4 Mbit; exact part
not yet read from the board). It is followed by a Nios II program running uC/OS-II that implements the
command protocol. No open-source tool turns a Cyclone III/IV bitstream into a netlist, so the practical way
into the logic is the Nios II software; see the tooling note in PROTOCOL.md.

## Open items

- Obtain `face.bin` (Sunrise firmware package) from a vendor update, or dump the Sunrise board flash.
- Reduce the remaining core setters (`SAT SAH SAC STT SVB SVC ...`) to argument layouts, and decode the getter reply formats. The command table itself is done (PROTOCOL.md).
- Read the FPGA part number from the board; check the 6 skipped LZO nodes in the JFFS2.
- Decode the SPI raw frame header (`SPI_FRAME_HEADER`) and the SD16/DM10 binary protocol in `device.so`.

## Video out and thermal-over-visible overlay (static analysis, nothing run)

Evidence for what the Hi3519V101 board (FM640-P, "type 2") can do. The two cameras the user owns map to the
EEVblog "Type 1" (backpack, no AI chip) and "Type 2" (fixed cable, Sunrise AI daughterboard).

- `ko/load3519v101` loads `hi3519v101_vou.ko detectCycle=0` (comment: "close dac detect") and
  `pinmux.sh -vo BT1120` (digital video out). The HDMI transmitter driver (`hi_sil9136.ko`, 1080p30 or 4K30 modes)
  is present in the script but commented out.
- `hisi.so` opens and configures a VO device (`hisi_config_vodev`, `hi35xx_vodev_*`) and links the VO, VPSS,
  VGS (`AddOsdTask`, `AddScaleTask`, `AddCoverTask`, `AddDrawLineTask`) and TDE (`BitmapMaskBlend`, `MultiBlending`) calls.
- `dali.cfg`: `[SYSTEM] Output` = PAL/NTSC, and `[GPIO] CVBS_SEL` = GPIO0_6, output, default 0, commented `0:hi3516d`.
  So a GPIO chooses the source of the analog output; which source is "1" is not stated.
- `[AJUST]` holds `IPCPos1X/Y`, `IPCPos2X/Y` and `DMPos1X/Y`, `DMPos2X/Y`: two corresponding corners of the thermal
  image in the visible image (`IPCResolution = 1080p`), which is an alignment table for thermal-to-visible mapping.
- The shipped firmware outputs two separate streams (`[VENC0]` 640x480 25 fps thermal, `[VENC1]` 1920x1080 5 fps visible)
  and draws face boxes and temperatures on each (`ccd_draw_face_with_temp`, `ir_draw_face_with_temp`).
  No string indicates it blends the thermal picture over the visible one.
- Thermal frames reach the SoC through a parallel VI port (`[IPCAMERA]` 640x480, raw 50 fps, temperature 25 fps) or
  over SPI (`SPI_FRAME_HEADER`); which one the type-2 board uses was not determined.

## Network access to the type 2 Linux board (static analysis, not yet tried on a camera)

All of this is from the type 2 NAND image.

- **Web UI defaults** (`/app/config/lighttpd.user.def`): `admin` / `admin` and `super` / `871897`. The unit may have changed them.
- **Root password**: `/app/config/passwd.def` holds the DES-crypt hash `teDfKMagyVPkM`, which is **`DLroot`** (checked offline).
  `/etc/passwd` is empty in the image; `userctrl.so` copies `passwd.def` over it at runtime.
- **`upgrade` service**: `/etc/init.d/S90app` runs `/bin/upgrade -b`, a TCP server on **port 19999**. After a
  password check against the system user database it can write files and run commands.
  One quirk: a user whose password field is empty is accepted with any password.
  Wire format (decoded from the binary, `tools/upgrade_client.py` implements it):

  | Frame | Layout |
  |---|---|
  | header | `55 AA AA 55`, type (u32 big endian), length (u32 big endian), 4 reserved bytes |
  | login request | type `0x80`, length `0x24`, payload = user[16] + password[20], NUL padded, sent in one segment |
  | login reply | type `0x81`, payload u32: `0` accepted, `1` rejected and the connection closes |
  | put file | type `0`, length = 128 + N, payload = path[128] + N bytes of data |
  | run command | type `1`, payload = command line (max 1024). It is split on spaces and passed to `execvp`: no shell, quoting or pipes |
  | output | type `2`, payload = stdout and stderr |
  | status | type `3`, payload u32: exit status, or `0xFFFFFFFF` on failure |

  The client was checked only against a loopback mock built from the same reading of the code, so it confirms the
  byte layout is self-consistent, not that the real daemon accepts it.
  Example: `python upgrade_client.py <camera-ip> run -P DLroot telnetd`. Telnet and FTP are commented out in `S90app`.
- **Web firmware update**: the CGI decrypts uploads with `openssl enc -aes-256-cbc -d -k key` (password `key`) and the
  update script installs the tarball over `/` at next boot, with no signature check seen. A crafted tarball could enable
  telnet persistently; a bad one could leave the camera boot-looping.

# Thermal camera firmware reverse-engineering notes

Findings from dumping and decoding the flash of the thermal camera units this
controller talks to (2026-12-08). Nothing here is needed to build the ESP32
firmware; it is reference material for the cameras themselves.

Two units were dumped:

| Unit | What it is | Flash dumped |
|---|---|---|
| **FM640-P** (small) | Main board `DL-0-212-A-1.2` (HiSilicon Hi3519V101, SK hynix DDR3, Winbond `25N01G…` 1 Gbit SPI NAND) plus a **Horizon Sunrise** AI daughterboard (`IPC V02`, 18-03-22) on connector J11 | 1 Gbit SPI NAND |
| **Larger unit with "backpack"** | Separate design, no Sunrise chip | 16 MiB and 32 MiB images (no spare area) |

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

### Sunrise AI chip

- Attached to the Hi3519 over SPI (`app.sh` sets `SPI_NUM=1`, runs `run_sunrise`, then `/update/sunrise.sh` if present).
- `libbif_interface.so` ("BIF") exposes SPI register and DDR read/write, `bif_load_model`, and result getters for
  skeleton, feature and track. So the host loads the model or firmware into the Sunrise chip at runtime.
- **Not found yet:** the actual Sunrise firmware/model blob. `/update` is not in the image, so it may only exist inside
  upgrade packages. Candidates to inspect: `/app/ware_param.bin`, `/app/table.bin`, `/app/dlv_*.bin`, `/app/hw-ips`.

## Backpack unit dumps (not decoded in depth)

- `backpack_256thermalcam.bin` (32 MiB): starts with an ARM vector table (`1a0400ea 14f09fe5 ...`), a U-Boot image
  header at `0x100000`, and ~1,300 JFFS2 node headers starting at `0x40000c`, so probably JFFS2 from `0x400000`.
  Not extracted yet (needs `jefferson` or a Linux mount).
- `backpack_128thermalcam.bin` (16 MiB): about three quarters erased (`0xFF`); no filesystem signature found.
- A third file, `128thermalcam_NTSC.bin` (16 MiB, from Downloads), differs from `backpack_128thermalcam.bin`. It is
  not stored here because its provenance is unclear.
- Sizes (16/32 MiB, no spare) suggest SPI NOR; that is an inference, not verified.

## FPGA

No FPGA bitstream signature (Xilinx, iCE40, ECP5, Gowin, Altera) was found in any dump and no FPGA is visible in the
FM640-P photos. If one exists it is probably on the backpack-unit side with its bitstream in a separate config flash.

## Open items

- Locate the Sunrise firmware/model blob.
- Extract the JFFS2 partition of the backpack 256 image and look at the 128 image's LZMA blobs.
- Identify the FPGA (if any) and where its bitstream lives.

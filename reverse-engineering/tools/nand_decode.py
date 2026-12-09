#!/usr/bin/env python3
"""Decode a raw HiSilicon (Hi3519V101 FMC) SPI-NAND dump: 2048+64 byte pages, 8-bit/1KiB BCH.

usage: nand_decode.py raw_dump.bin [out_data.bin [out_logical.bin]] [--correct]
  out_data.bin    2048 data bytes per page (ECC bytes removed)
  out_logical.bin 2048 data + the original 64-byte spare per page (input for yaffs_extract.py)

Physical page layout (offsets inside one 2112-byte page), derived by reverse engineering:
  sector 0: message = raw[0:1040]                         parity = raw[1040:1054]
  sector 1: message = raw[1054:2048]+raw[2050:2064]+raw[2048:2050]+raw[2078:2108]
                                                          parity = raw[2064:2078]
  raw[2108:2112] is not protected.
  logical data (2048 B) = raw[0:1040] + raw[1054:2048] + raw[2050:2064]
  logical OOB  (32 B)   = raw[2048:2050] + raw[2078:2108]   (YAFFS2 tags start at raw[2078])
Code: BCH t=8, 14 parity bytes, prim_poly 0x4443; message and parity are stored bit-inverted and
the bit order is swapped (bchlib: BCH(8, prim_poly=0x4443, swap_bits=True) applied to ~msg, ~parity).
Pages 0 and 1: the first 32 bytes are stored inverted on flash (U-Boot vectors); left as stored.

Needs: pip install numpy bchlib
"""
import sys, struct, zlib
import numpy as np, bchlib

PAGES, PS = 65536, 2112
S0, P0 = np.r_[0:1040], np.r_[1040:1054]
S1, P1 = np.r_[1054:2048, 2050:2064, 2048:2050, 2078:2108], np.r_[2064:2078]
SECT = [(S0, P0), (S1, P1)]
bch = bchlib.BCH(8, prim_poly=0x4443, swap_bits=True)


def check_sector(page, s, correct=False):
    """Return number of bit errors (-1 = uncorrectable); optionally fix `page` in place."""
    mi, pi = SECT[s]
    idx = np.r_[mi, pi]
    if (page[idx] == 255).all():
        return 0                              # erased sector
    msg, ecc = bytearray(page[mi] ^ 255), bytearray(page[pi] ^ 255)
    n = bch.decode(bytes(msg), bytes(ecc))
    if n > 0 and correct:
        bch.correct(msg, ecc)
        page[mi] = np.frombuffer(bytes(msg), np.uint8) ^ 255
        page[pi] = np.frombuffer(bytes(ecc), np.uint8) ^ 255
    return n


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    correct = '--correct' in sys.argv
    raw = np.fromfile(args[0], np.uint8)
    if raw.size != PAGES * PS:
        sys.exit(f'expected {PAGES*PS} bytes (65536 x 2112), got {raw.size}')
    raw = raw.reshape(PAGES, PS)
    hist = {}
    for p in range(PAGES):
        if p < 2:
            raw[p, :32] ^= 255                # pages 0/1: first 32 bytes are stored inverted
        for s in (0, 1):
            n = check_sector(raw[p], s, correct)
            hist[n] = hist.get(n, 0) + 1
        if p < 2:
            raw[p, :32] ^= 255                # keep them as stored on flash
    print('bit errors per sector (-1 = uncorrectable):', dict(sorted(hist.items())))
    data = np.concatenate([raw[:, 0:1040], raw[:, 1054:2048], raw[:, 2050:2064]], 1).tobytes()
    h = data[0x100000:0x100040]
    magic, hcrc, _, size, _, _, dcrc = struct.unpack('>IIIIIII', h[:28])
    if magic == 0x27051956:
        got = zlib.crc32(data[0x100040:0x100040 + size]) & 0xffffffff
        print(f'uImage at 0x100000: payload CRC {got:08x} (want {dcrc:08x}) ->', 'OK' if got == dcrc else 'FAIL')
    if len(args) > 1:
        open(args[1], 'wb').write(data)
        print('wrote', args[1], len(data), 'bytes')
    if len(args) > 2:
        logical = np.concatenate([raw[:, 0:1040], raw[:, 1054:2048], raw[:, 2050:2064], raw[:, 2048:2112]], 1)
        logical.tofile(args[2])
        print('wrote', args[2], logical.size, 'bytes')


if __name__ == '__main__':
    main()

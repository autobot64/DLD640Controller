#!/usr/bin/env python3
"""Minimal JFFS2 extractor (little-endian, zlib/none/rtime/lzo-if-available).
usage: jffs2_extract.py image outdir [start_offset]
Handles the backpack unit's NOR image (JFFS2 at 0x400000)."""
import os, struct, sys, zlib, collections
img = open(sys.argv[1], 'rb').read()
out = sys.argv[2]
pos = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0
MAGIC = 0x1985
inodes = collections.defaultdict(list)   # ino -> [(version, off, dsize, compr, data, isize, mode)]
dirents = {}                              # (pino,name) -> (version, ino, type)
stats = collections.Counter()
try:
    import lzo
except Exception:
    lzo = None

def rtime(src, dstlen):
    dst = bytearray(dstlen); pos = [0]*256; outp = 0; i = 0
    while outp < dstlen:
        v = src[i]; i += 1; dst[outp] = v; outp += 1
        rep = src[i]; i += 1
        bp = pos[v]; pos[v] = outp
        if rep:
            for _ in range(rep):
                dst[outp] = dst[bp]; outp += 1; bp += 1
    return bytes(dst)

end = len(img)
p = pos
while p + 12 <= end:
    if img[p:p+2] != b'\x85\x19':
        p += 4; continue
    magic, ntype, tot, hcrc = struct.unpack_from('<HHII', img, p)
    if zlib.crc32(img[p:p+8], 0xffffffff) ^ 0xffffffff != hcrc and (zlib.crc32(img[p:p+8]) != hcrc):
        # JFFS2 uses crc32 with init 0, no final xor
        pass
    if tot < 12 or p + tot > end:
        p += 4; continue
    if ntype == 0xE002 and tot >= 68:
        (ino, ver, mode, uid, gid, isize, at, mt, ct, off, csize, dsize, compr, ucompr, flags, dcrc, ncrc) = \
            struct.unpack_from('<IIIHHIIIIIIIBBHII', img, p + 12)
        data = img[p+68:p+68+csize]
        inodes[ino].append((ver, off, dsize, compr, data, isize, mode))
        stats['inode'] += 1
    elif ntype == 0xE001 and tot >= 40:
        pino, ver, ino, mct, nsize, typ = struct.unpack_from('<IIIIBB', img, p + 12)
        name = img[p+40:p+40+nsize].decode('utf-8', 'replace')
        k = (pino, name)
        if k not in dirents or dirents[k][0] < ver:
            dirents[k] = (ver, ino, typ)
        stats['dirent'] += 1
    else:
        stats['other_%04x' % ntype] += 1
    p += (tot + 3) & ~3
print('nodes', dict(stats))

def decomp(compr, data, dsize):
    if compr in (0, 4): return data
    if compr == 1: return b'\0' * dsize
    if compr == 2: return rtime(data, dsize)
    if compr == 6: return zlib.decompress(data)
    if compr == 7 and lzo: return lzo.decompress(data, False, dsize)
    raise ValueError('compr %d unsupported' % compr)

# build tree
children = collections.defaultdict(dict)
for (pino, name), (ver, ino, typ) in dirents.items():
    if ino == 0: continue
    children[pino][name] = (ino, typ)
os.makedirs(out, exist_ok=True)
manifest = []; bad = collections.Counter()
def walk(ino, path):
    for name, (c, typ) in sorted(children.get(ino, {}).items()):
        rel = path + '/' + name
        dst = os.path.join(out, *rel.strip('/').split('/'))
        nodes = sorted(inodes.get(c, []), key=lambda n: n[0])
        mode = nodes[-1][6] if nodes else 0
        if typ == 4:
            os.makedirs(dst, exist_ok=True); manifest.append(f'd {mode&0o7777:04o} {rel}'); walk(c, rel)
        elif typ == 8:
            isize = nodes[-1][5] if nodes else 0
            buf = bytearray(isize)
            for ver, off, dsize, compr, data, _, _ in nodes:
                try:
                    chunk = decomp(compr, data, dsize)
                except Exception as e:
                    bad[str(e)] += 1; continue
                buf[off:off+len(chunk)] = chunk
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            open(dst, 'wb').write(buf)
            manifest.append(f'f {mode&0o7777:04o} {isize:>9} {rel}')
        elif typ == 10:
            tgt = b''.join(decomp(n[3], n[4], n[2]) for n in nodes[-1:]).decode('utf-8','replace')
            manifest.append(f'l {rel} -> {tgt}')
        else:
            manifest.append(f's {typ} {rel}')
walk(1, '')
open(os.path.join(out, '_MANIFEST.txt'), 'w', encoding='utf-8').write('\n'.join(manifest) + '\n')
print('entries', len(manifest), 'decompress errors', dict(bad))

#!/usr/bin/env python3
"""Minimal YAFFS2 extractor for raw NAND dumps (2048+64 pages), Hisilicon hinand OOB layout.
Packed tags2 live at spare offset 30: seq(4) obj_id(4) chunk_id(4) n_bytes(4).
usage: yaffs_extract.py dump.bin outdir [start_page] [num_pages]
"""
import os, struct, sys, collections

dump, outdir = sys.argv[1], sys.argv[2]
START = int(sys.argv[3]) if len(sys.argv) > 3 else 2560
NPAGES = int(sys.argv[4]) if len(sys.argv) > 4 else 57344
DS, SS = 2048, 64
PS = DS + SS
PPB = 64
EXTRA = 0x80000000

data = open(dump, 'rb').read()
total = len(data) // PS

# newest header per object / newest chunk per (obj, chunk)
hdrs = {}    # obj -> (key, page, parent, type)
chunks = {}  # (obj, chunk) -> (key, page, nbytes)
stats = collections.Counter()

for p in range(START, min(START + NPAGES, total)):
    pg = data[p * PS:(p + 1) * PS]
    sp = pg[DS:]
    if sp[:2] != b'\xff\xff' and (p % PPB == 0 or p % PPB == 1):
        stats['badblock?'] += 1
    if sp[30:46] == b'\xff' * 16:
        stats['empty'] += 1
        continue
    seq, obj, chunk, nb = struct.unpack_from('<IIII', sp, 30)
    if seq in (0, 0xffffffff) or seq < 0x1000 or seq > 0xfff00000:
        stats['badseq'] += 1
        continue
    key = (seq, p)
    if chunk & EXTRA:
        obj &= 0x0fffffff
        if obj == 0 or obj > 0x3ffff:
            stats['badobj'] += 1
            continue
        t, parent = struct.unpack_from('<II', pg, 0)
        if t > 5:
            stats['badhdr'] += 1
            continue
        old = hdrs.get(obj)
        if old is None or key > old[0]:
            hdrs[obj] = (key, p, parent, t)
        stats['hdr'] += 1
    else:
        if nb == 0 or nb > DS or obj > 0x3ffff or obj == 0:
            stats['baddata'] += 1
            continue
        k = (obj, chunk)
        old = chunks.get(k)
        if old is None or key > old[0]:
            chunks[k] = (key, p, nb)
        stats['data'] += 1

print('stats', dict(stats), 'objects', len(hdrs), 'chunks', len(chunks))

def read_hdr(p):
    pg = data[p * PS:p * PS + DS]
    t, parent = struct.unpack_from('<II', pg, 0)
    name = pg[10:10 + 256].split(b'\0')[0].decode('utf-8', 'replace')
    mode, uid, gid, at, mt, ct, size_lo, equiv = struct.unpack_from('<IIIIIIII', pg, 268)
    alias = pg[300:300 + 160].split(b'\0')[0].decode('utf-8', 'replace')
    size_hi = struct.unpack_from('<I', pg, 496)[0]
    size = size_lo | (size_hi << 32 if size_hi != 0xffffffff else 0)
    return dict(type=t, parent=parent, name=name, mode=mode, size=size, equiv=equiv, alias=alias)

info = {o: read_hdr(h[1]) for o, h in hdrs.items()}
UNLINKED, DELETED = 3, 4

def path_of(o, depth=0):
    if o == 1:
        return ''
    if o not in info or depth > 64:
        return None
    i = info[o]
    if i['parent'] in (UNLINKED, DELETED):
        return None
    pp = path_of(i['parent'], depth + 1)
    if pp is None:
        return None
    return pp + '/' + i['name'] if pp else i['name']

os.makedirs(outdir, exist_ok=True)
manifest = []
nfile = ndir = nlink = nspec = nbad = 0
for o in sorted(info):
    if o == 1:
        continue
    i = info[o]
    rel = path_of(o)
    if not rel:
        nbad += 1
        continue
    dst = os.path.join(outdir, *rel.split('/'))
    t = i['type']
    if t == 3:
        os.makedirs(dst, exist_ok=True); ndir += 1
        manifest.append(f"d {i['mode']&0o7777:04o} /{rel}")
    elif t == 1:
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        size = i['size']
        buf = bytearray(size)
        missing = 0
        nch = (size + DS - 1) // DS
        for c in range(1, nch + 1):
            ch = chunks.get((o, c))
            if ch is None:
                missing += 1
                continue
            pg = data[ch[1] * PS:ch[1] * PS + DS]
            off = (c - 1) * DS
            n = min(ch[2], size - off)
            buf[off:off + n] = pg[:n]
        with open(dst, 'wb') as f:
            f.write(buf)
        nfile += 1
        manifest.append(f"f {i['mode']&0o7777:04o} {size:>9} /{rel}" + (f"  MISSING_CHUNKS={missing}/{nch}" if missing else ''))
    elif t == 2:
        nlink += 1
        manifest.append(f"l {i['mode']&0o7777:04o} /{rel} -> {i['alias']}")
    elif t == 4:
        manifest.append(f"h /{rel} => obj {i['equiv']}")
    else:
        nspec += 1
        manifest.append(f"s {i['mode']&0o7777:04o} /{rel}")
with open(os.path.join(outdir, '_MANIFEST.txt'), 'w', encoding='utf-8') as f:
    f.write('\n'.join(manifest) + '\n')
print(f'files={nfile} dirs={ndir} symlinks={nlink} special={nspec} dropped(unlinked/deleted/orphan)={nbad}')

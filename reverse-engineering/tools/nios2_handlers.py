#!/usr/bin/env python3
"""Summarise each command handler found in the Nios II dispatcher: atoi calls, range compares, reply bytes.
usage: nios2_handlers.py flash.bin"""
import struct, sys, json
sys.path.insert(0, '.')
import nios2dis as N
d = open(sys.argv[1], 'rb').read()
ins = [(o + N.K, struct.unpack_from('<I', d, o)[0]) for o in range(0x80001, 0x10e000, 4)]
idx = {va: i for i, (va, _) in enumerate(ins)}
cmds = {}
for i in range(len(ins) - 2):
    va, w = ins[i]
    if (w & 0x3f) == 0x34 and (w >> 27) & 31 == 0:
        rb = (w >> 22) & 31; hi = (w >> 6) & 0xffff
        w2 = ins[i + 1][1]
        if (w2 & 0x3f) in (0x14, 0x04) and (w2 >> 27) & 31 == rb and (w2 >> 22) & 31 == rb:
            lo = (w2 >> 6) & 0xffff
            v = ((hi << 16) + (lo if (w2 & 0x3f) == 0x14 else N.s16(lo))) & 0xffffffff
            bs = v.to_bytes(4, 'big')
            if bs[3] == 0x2c and bs[:3].isalpha() and all(65 <= c <= 90 for c in bs[:3]):
                w3 = ins[i + 2][1]
                if (w3 & 0x3f) == 0x26 and (w3 >> 22) & 31 == rb:
                    cmds[bs[:3].decode()] = ins[i + 2][0] + 4 + N.s16((w3 >> 6) & 0xffff)
def stub(addr):
    """follow the dispatcher stub: collect calls until 'br 0x10034600'"""
    i = idx[addr]; calls = []; pre = []
    while True:
        va, w = ins[i]; op = w & 0x3f
        if op == 0x00: calls.append(((w >> 6) << 2) | (va & 0xf0000000))
        elif op == 0x06: break
        else: pre.append(N.dec(w, va))
        i += 1
    return calls, pre
def summarize(fa):
    i = idx.get(fa)
    if i is None: return None
    atoi = 0; cmps = []; wrote = set(); calls = 0
    for k in range(i, min(i + 700, len(ins))):
        va, w = ins[k]; t = N.dec(w, va)
        if t == 'ret': break
        if t.startswith('call 0x10073cd8'): atoi += 1
        elif t.startswith('call'): calls += 1
        op = w & 0x3f; imm = (w >> 6) & 0xffff
        if op in (0x28, 0x10, 0x08, 0x30, 0x18, 0x20) and (w >> 22) & 31 == (w >> 27 & 31 if False else (w >> 22) & 31):
            cmps.append((N.IT[op], N.s16(imm) if op in (0x10, 0x08, 0x18, 0x20) else imm))
    return atoi, cmps, calls
out = {}
for c, a in sorted(cmds.items()):
    calls, pre = stub(a)
    s = summarize(calls[0]) if calls else None
    out[c] = dict(stub=hex(a), fn=hex(calls[0]) if calls else None, arg_byte=any('7' in p and 'addi' in p for p in pre), atoi=s[0] if s else None,
                  cmps=[f'{n} {v}' for n, v in s[1] if not (n == 'cmpeqi' and v in (44,))][:8] if s else None)
for c, v in out.items(): print(c, v)
json.dump(out, open('core_handlers.json', 'w'), indent=1)

#!/usr/bin/env python3
"""Tiny ARM(32) function disassembler for the camera's ELF .so files.
Annotates literal-pool loads with the string/address they point to and PLT calls with import names.
usage: armdis.py lib.so function_name|0xaddr [--thumb]"""
import sys, struct
from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection
import capstone
path, target = sys.argv[1], sys.argv[2]
thumb = '--thumb' in sys.argv
f = open(path, 'rb'); e = ELFFile(f)
data = open(path, 'rb').read()
segs = [(p['p_vaddr'], p['p_offset'], p['p_filesz']) for p in e.iter_segments() if p['p_type'] == 'PT_LOAD']
def rd(va, n):
    for v, o, s in segs:
        if v <= va < v + s: return data[o + va - v:o + va - v + n]
    return b''
def cstr(va):
    b = rd(va, 120)
    if not b: return None
    s = b.split(b'\0')[0]
    if len(s) >= 2 and all(32 <= c < 127 or c in (9, 10, 13) for c in s): return s.decode('latin1')
    return None
syms = {}
for sec in (e.get_section_by_name('.symtab'), e.get_section_by_name('.dynsym')):
    if sec:
        for s in sec.iter_symbols():
            if s['st_value']: syms[s['st_value'] & ~1] = (s.name, s['st_size'])
# PLT import names: parse .rel.plt order
plt = e.get_section_by_name('.plt'); relplt = e.get_section_by_name('.rel.plt'); dynsym = e.get_section_by_name('.dynsym')
imp = {}
got_names = {}
for r in relplt.iter_relocations():
    got_names[r['r_offset']] = dynsym.get_symbol(r['r_info_sym']).name
# plt entries: 'add ip,pc,#x; add ip,ip,#y; ldr pc,[ip,#z]!' (12 bytes) after 20-byte header
md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_ARM)
md.detail = False
pa = plt['sh_addr']
code = rd(pa, plt['sh_size'])
for off in range(20, len(code) - 11, 12):
    ins = list(md.disasm(code[off:off + 12], pa + off))
    if len(ins) == 3:
        try:
            def imm(t):
                parts = [int(q.strip().lstrip('#').rstrip(']!'), 0) for q in t.split('#')[1:]]
                if len(parts) == 2:
                    a, r = parts; return ((a >> r) | (a << (32 - r))) & 0xffffffff
                return parts[0]
            x = imm(ins[0].op_str); y = imm(ins[1].op_str); z = imm(ins[2].op_str)
            got = (pa + off + 8 + x) + y + z
            imp[pa + off] = got_names.get(got, '?')
        except Exception: pass
if target.startswith('0x'): start = int(target, 16); size = int(sys.argv[3], 0) if len(sys.argv) > 3 and not sys.argv[3].startswith('-') else 256
else:
    start = next(a for a, (n, s) in syms.items() if n == target); size = syms[start][1]
md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB if thumb else capstone.CS_MODE_ARM)
code = rd(start, size)
insns = list(md.disasm(code, start))
pend = {}   # reg -> literal value awaiting pc-relative add
for idx, i in enumerate(insns):
    note = ''
    if i.mnemonic == 'ldr' and '[pc, #' in i.op_str:
        off = int(i.op_str.split('#')[1].rstrip(']'), 0)
        lit = i.address + 8 + off
        v = struct.unpack('<I', rd(lit, 4) or bytes(4))[0]
        reg = i.op_str.split(',')[0].strip()
        pend[reg] = v
        s_ = cstr(v) if v > 0x1000 else None
        note = f'  ; =0x{v:x}' + (f' "{s_}"' if s_ else '')
    elif i.mnemonic == 'add' and 'pc' in i.op_str:
        ops = [o.strip() for o in i.op_str.split(',')]
        src = [o for o in ops[1:] if o != 'pc']
        if len(ops) == 3 and src and src[0] in pend:
            t = (pend[src[0]] + i.address + 8) & 0xffffffff
            s_ = cstr(t)
            nm = syms.get(t, ('',))[0]
            note = f'  ; ->0x{t:x}' + (f' "{s_}"' if s_ else '') + (f' <{nm}>' if nm else '')
    elif i.mnemonic in ('bl', 'b') and i.op_str.startswith('#'):
        t = int(i.op_str[1:], 0)
        n = imp.get(t) or (syms.get(t, ('',))[0])
        if n: note = f'  ; {n}'
    print(f'{i.address:06x}: {i.mnemonic:7s} {i.op_str}{note}')

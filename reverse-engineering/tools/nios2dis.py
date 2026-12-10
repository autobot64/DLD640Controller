#!/usr/bin/env python3
"""Small Nios II (little-endian, 32-bit) disassembler for the Dali core's software image.
usage: nios2dis.py flash.bin [file_offset_start file_offset_end]   (default: whole code region)
Words are read at file offsets = 1 (mod 4); virtual address = file_offset + 0x0FF8011B."""
import struct, sys
K = 0x0FF8011B
IT = {0x00:'call',0x01:'jmpi',0x03:'ldbu',0x04:'addi',0x05:'stb',0x06:'br',0x07:'ldb',0x08:'cmpgei',0x0b:'ldhu',0x0c:'andi',
      0x0d:'sth',0x0e:'bge',0x0f:'ldh',0x10:'cmplti',0x14:'ori',0x15:'stw',0x16:'blt',0x17:'ldw',0x18:'cmpnei',0x1c:'xori',
      0x1e:'bne',0x20:'cmpeqi',0x26:'beq',0x27:'ldbuio',0x28:'cmpgeui',0x2b:'ldhuio',0x2c:'andhi',0x2e:'bgeu',0x30:'cmpltui',
      0x34:'orhi',0x36:'bltu',0x37:'ldwio',0x38:'flushd',0x3c:'xorhi',0x13:'stbio',0x1b:'sthio',0x35:'stwio',0x24:'muli'}
RT = {0x01:'eret',0x02:'roli',0x03:'rol',0x04:'flushp',0x05:'ret',0x06:'nor',0x07:'mulxuu',0x08:'cmpge',0x09:'bret',0x0b:'ror',
      0x0c:'flushi',0x0d:'jmp',0x0e:'and',0x10:'cmplt',0x12:'slli',0x13:'sll',0x16:'or',0x17:'mulxsu',0x18:'cmpne',0x1a:'srli',
      0x1b:'srl',0x1c:'nextpc',0x1d:'callr',0x1e:'xor',0x1f:'mulxss',0x20:'cmpeq',0x24:'divu',0x25:'div',0x26:'rdctl',0x27:'mul',
      0x28:'cmpgeu',0x29:'initi',0x2d:'trap',0x2e:'wrctl',0x30:'cmpltu',0x31:'add',0x34:'break',0x36:'sync',0x39:'sub',0x3a:'srai',0x3b:'sra'}
def s16(v): return v-0x10000 if v&0x8000 else v
def dec(w, va):
    op=w&0x3f; a=(w>>27)&31; b=(w>>22)&31; imm=(w>>6)&0xffff
    r=lambda n:'r%d'%n
    if op==0x3a:
        opx=(w>>11)&0x3f; c=(w>>17)&31; n=RT.get(opx,'r?%02x'%opx)
        if n=='ret': return 'ret'
        if n in('jmp','callr'): return f'{n} {r(a)}'
        if n in('slli','srli','srai','roli'): return f'{n} {r(c)}, {r(a)}, {(w>>6)&31}'
        if n in('rdctl',): return f'rdctl {r(c)}, ctl{(w>>6)&31}'
        if n=='wrctl': return f'wrctl ctl{(w>>6)&31}, {r(a)}'
        return f'{n} {r(c)}, {r(a)}, {r(b)}'
    n=IT.get(op,'i?%02x'%op)
    if op==0x00: return f'call 0x{((w>>6)<<2)|(va&0xf0000000):x}'
    if op==0x01: return f'jmpi 0x{((w>>6)<<2)|(va&0xf0000000):x}'
    if op in(0x06,): return f'br 0x{va+4+s16(imm):x}'
    if op in(0x0e,0x16,0x1e,0x26,0x2e,0x36): return f'{n} {r(a)}, {r(b)}, 0x{va+4+s16(imm):x}'
    if op in(0x03,0x04,0x05,0x07,0x0b,0x0d,0x0f,0x15,0x17,0x13,0x1b,0x35,0x27,0x2b,0x37):
        if n.startswith('ld') or n.startswith('st'): return f'{n} {r(b)}, {s16(imm)}({r(a)})'
        return f'{n} {r(b)}, {r(a)}, {s16(imm)}'
    if op in(0x08,0x10,0x18,0x20): return f'{n} {r(b)}, {r(a)}, {s16(imm)}'
    return f'{n} {r(b)}, {r(a)}, 0x{imm:x}'
if __name__=='__main__':
    d=open(sys.argv[1],'rb').read()
    lo=int(sys.argv[2],0) if len(sys.argv)>2 else 0x80001
    hi=int(sys.argv[3],0) if len(sys.argv)>3 else 0x10e000
    for o in range(lo,hi,4):
        w=struct.unpack_from('<I',d,o)[0]
        print(f'{o+K:08x}: {dec(w,o+K)}')

#!/usr/bin/env python3
"""Trace the message-id switch in dm60com_send_loop / dm60com_proc_loop: for every `cmp rX, rY` whose rY was
set by movw/movt/mov immediate, print the id, the branch target, and the first strings/commands in that block."""
import sys, re, subprocess
fn = sys.argv[2]
out = subprocess.run([sys.executable, '-I', __file__.replace('dm60_cases.py', 'armdis.py'), sys.argv[1], fn], capture_output=True, text=True).stdout.splitlines()
ins = []
for l in out:
    m = re.match(r'([0-9a-f]+): (\S+)\s*(.*)', l)
    if m: ins.append((int(m.group(1), 16), m.group(2), m.group(3)))
addr_idx = {a: i for i, (a, _, _) in enumerate(ins)}
regs = {}
cases = []
for i, (a, mn, op) in enumerate(ins):
    ops = op.split(';')[0]
    if mn == 'movw':
        r, v = [x.strip() for x in ops.split(',')]; regs[r] = int(v.lstrip('#'), 0)
    elif mn == 'movt':
        r, v = [x.strip() for x in ops.split(',')]; regs[r] = (regs.get(r, 0) & 0xffff) | (int(v.lstrip('#'), 0) << 16)
    elif mn == 'mov' and '#' in ops:
        r, v = [x.strip() for x in ops.split(',', 1)]; regs[r] = int(v.lstrip('#'), 0)
    elif mn == 'cmp':
        p = [x.strip() for x in ops.split(',')]
        if len(p) == 2:
            v = int(p[1].lstrip('#'), 0) if p[1].startswith('#') else regs.get(p[1])
            if v is not None and i + 1 < len(ins) and ins[i + 1][1] in ('beq', 'bne'):
                t = int(ins[i + 1][2].split(';')[0].strip().lstrip('#'), 0)
                cases.append((a, v, ins[i + 1][1], t))
def block(t, n=14):
    res = []; j = addr_idx.get(t)
    if j is None: return res
    for k in range(j, min(j + 160, len(ins))):
        a, mn, op = ins[k]
        m = re.search(r'"(.*)"', op)
        if m and not any(x in m.group(1) for x in ('recv_loop', 'send_loop', 'line=', 'pthread')):
            res.append(m.group(1).strip().replace('\n', '\n'))
            if len(res) >= n: break
        if mn == 'b' and k > j + 3: break
    return res
for a, v, br, t in cases:
    if br == 'beq':
        print(f'{a:06x} id=0x{v:x} -> {t:06x}: {block(t, 6)}')

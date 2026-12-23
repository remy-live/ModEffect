#!/usr/bin/env python3
"""imm.py f_addr... : the texts a function builds from immediates (mov/movk whose bytes are printable)"""
import sys, subprocess, re
for f in sys.argv[1:]:
    o = subprocess.run(['python3', 'show.py', f], capture_output=True, text=True).stdout.split('\n')
    reg = {}
    for l in o:
        m = re.match(r'\s*(\d+) (movk?)\s+([wx]\d+), #0x([0-9a-f]+)(?:, lsl #(\d+))?', l)
        if not m: continue
        i, op, r, v, sh = int(m.group(1)), m.group(2), m.group(3)[1:], int(m.group(4), 16), int(m.group(5) or 0)
        if op == 'mov': reg[r] = (i, v)
        elif r in reg: reg[r] = (reg[r][0], (reg[r][1] & ~(0xffff << sh)) | (v << sh))
        else: continue
        i0, val = reg[r]
        b = val.to_bytes(8, 'little').rstrip(b'\0')
        if len(b) >= 2 and all(32 <= c < 127 for c in b): print(f, i0, repr(b.decode()))

#!/usr/bin/env python3
"""consts.py mine_name ref_name : float constants (mov/movk pairs and fmov #imm) of one function, in mine only / in the reference only"""
import sys, pickle, struct, re, collections
from funcs import functions
mine = functions('../bench/new.so', True); ref = pickle.load(open('/home/claude/dw/mfx-screen.lv2/mfx-screen.so.funcs.pkl', 'rb'))
def consts(f):
    c = collections.Counter(); pend = {}
    for ad, mn, op in f:
        m = re.match(r'(w\d+), #(0x[0-9a-f]+)$', op)
        if mn == 'mov' and m:
            v = int(m.group(2), 16); pend[m.group(1)] = v
            if v > 0xffff and v & 0xffff == 0: c['%.7g' % struct.unpack('<f', struct.pack('<I', v))[0]] += 1
        m = re.match(r'(w\d+), #(0x[0-9a-f]+), lsl #16', op)
        if mn == 'movk' and m:
            v = (pend.get(m.group(1), 0) & 0xFFFF) | (int(m.group(2), 16) << 16)
            c['%.7g' % struct.unpack('<f', struct.pack('<I', v))[0]] += 1
        m = re.search(r'#(-?\d\.\d+e[+-]\d+)', op)
        if mn == 'fmov' and m: c['%.7g' % float(m.group(1))] += 1
    return c
a = consts(mine[sys.argv[1]]); b = consts(ref[sys.argv[2]])
print('mine only :', ' '.join('%s(x%d)' % (k, a[k] - b[k]) for k in sorted(a, key=float) if a[k] > b[k]))
print('ref only  :', ' '.join('%s(x%d)' % (k, b[k] - a[k]) for k in sorted(b, key=float) if b[k] > a[k]))

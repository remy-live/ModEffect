#!/usr/bin/env python3
"""ctltab.py lib.so : the control table (symbol, min, max, default) read out of a binary, found through "lock_foot" """
import sys, subprocess, struct
p = sys.argv[1]; b = open(p, 'rb').read()
rel = {}
for l in subprocess.run(['aarch64-linux-gnu-readelf', '-rW', p], capture_output=True, text=True).stdout.split('\n'):
    w = l.split()
    if len(w) >= 4 and 'RELATIVE' in l: rel[int(w[0], 16)] = int(w[-1], 16)
# load segments: file offset = vaddr - delta
segs = []
for l in subprocess.run(['aarch64-linux-gnu-readelf', '-lW', p], capture_output=True, text=True).stdout.split('\n'):
    w = l.split()
    if w and w[0] == 'LOAD': segs.append((int(w[2], 16), int(w[1], 16), int(w[4], 16)))
def off(v):
    for va, fo, sz in segs:
        if va <= v < va + sz: return v - va + fo
def cstr(v):
    o = off(v); e = b.index(b'\0', o); return b[o:e].decode('latin1')
s = b.index(b'lock_foot\0')
va = [x for x in segs if x[1] <= s < x[1] + x[2]][0]; sv = s - va[1] + va[0]
at = [a for a, t in rel.items() if t == sv][0]
start = at - 126 * 24
i = 0
while True:
    a = start + i * 24
    if a not in rel: break
    mn, mx, df = struct.unpack('<fff', b[off(a) + 8: off(a) + 20])
    print(i, cstr(rel[a]), '%g %g %g' % (mn, mx, df)); i += 1

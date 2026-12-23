#!/usr/bin/env python3
"""ptab.py : every run of pointers to text in the data of the B14 (tables of names), with its address"""
import pickle, sys
f = '/home/claude/dw/finisher.lv2/finisher.so'
d = open(f, 'rb').read()
rel, secs = pickle.load(open('/tmp/rel47.pkl', 'rb'))
def off(va):
    for n, a, o, sz in secs:
        if a and a <= va < a + sz: return o + va - a
def cstr(va):
    o = off(va); e = d.index(b'\0', o); return d[o:e].decode('latin1')
ks = sorted(k for k, v in rel.items() if 0x20170 <= v < 0x21200)
run = []
for k in ks + [0]:
    if run and k - run[-1] > 40:
        print(hex(run[0]), len(run), ' | '.join(cstr(rel[a]) for a in run)); run = []
    run.append(k)

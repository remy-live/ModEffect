#!/usr/bin/env python3
"""cv.py [ref|new] [symbol ...] : when each control output changes (time, value); default: both, all but level/gr"""
import sys, numpy as np
args = sys.argv[1:]; which = [a for a in args if a in ('ref', 'new')] or ['ref', 'new']; want = [a for a in args if a not in ('ref', 'new')]
for w in which:
    pf = __import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)), 'p21.txt')
    outs = [l.split()[4] for l in open(pf) if l.split()[1] == 'c' and l.split()[2] == 'o']
    d = np.fromfile('o_%s.cv' % w, dtype=np.float32).reshape(-1, len(outs))
    for k, s in enumerate(outs):
        if want and s not in want: continue
        if not want and s in ('level', 'gr', 'diag'): continue
        c = d[:, k]; ch = np.flatnonzero(np.diff(c) != 0) + 1
        print(w, s, '%.4g' % c[0], ' '.join('%.3f:%.4g' % ((i + 1) * 128 / 48000, c[i]) for i in ch[:14]), '...' if len(ch) > 14 else '')

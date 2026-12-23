#!/usr/bin/env python3
"""tr.py ports.txt < script : port symbols in `set` and `addr` lines become indices (lines for a port the build lacks are dropped)"""
import sys
ix = {l.split()[4]: l.split()[0] for l in open(sys.argv[1])}
for l in sys.stdin:
    w = l.split()
    if w and w[0] in ('set', 'addr') and not w[1].isdigit():
        if w[1] not in ix: continue
        w[1] = ix[w[1]]; l = ' '.join(w) + '\n'
    sys.stdout.write(l)

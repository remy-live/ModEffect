#!/usr/bin/env python3
"""calls.py : who calls whom in the B14 (functions by address, with their size)"""
import pickle, re, collections
ref = pickle.load(open('/home/claude/dw/finisher.lv2/finisher.so.funcs.pkl', 'rb'))
start = {f[0][0]: n for n, f in ref.items()}
for n, f in sorted(ref.items(), key=lambda kv: kv[1][0][0]):
    c = collections.Counter()
    for ad, mn, op in f:
        if mn == 'bl':
            t = int(op.split()[0], 16); c[start.get(t, 'plt_%x' % t)] += 1
    print('%s(%d): %s' % (n, len(f), ' '.join('%s*%d' % kv for kv in c.items())))

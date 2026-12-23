#!/usr/bin/env python3
"""ptab.py [least] : every run of pointers to text in the data of the reference (tables of names), with its address"""
import sys
from refbin import REL, cstr
least = int(sys.argv[1]) if len(sys.argv) > 1 else 3
run = []
def out():
    if len(run) >= least: print('%x (%d): %s' % (run[0][0], len(run), ' | '.join(t for _, t in run)))
for a in sorted(REL):
    t = cstr(REL[a], 60)
    if t is not None and (not run or a == run[-1][0] + 8): run.append((a, t))
    else:
        out(); run = [(a, t)] if t is not None else []
out()

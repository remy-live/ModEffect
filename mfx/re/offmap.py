#!/usr/bin/env python3
"""offmap.py : where functions have the same instructions but other offsets, list mine -> reference
   (the layout of Mfx read from the reference)"""
import pickle, re, collections, sys
from funcs import functions
mine = functions('../bench/new.so', True); ref = pickle.load(open('/home/claude/dw/mfx-screen.lv2/mfx-screen.so.funcs.pkl', 'rb'))
mp = collections.defaultdict(collections.Counter)
for l in open('pair.txt'):
    p = l.split()
    if len(p) < 5 or p[0] not in mine or p[2] not in ref: continue
    a = [x for x in mine[p[0]] if x[1] != 'nop']; b = [x for x in ref[p[2]] if x[1] != 'nop']
    if [x[1] for x in a] != [x[1] for x in b]: continue
    for (_, m1, o1), (_, m2, o2) in zip(a, b):
        n1 = re.findall(r'#(\d+)\]?', o1); n2 = re.findall(r'#(\d+)\]?', o2)
        if len(n1) == len(n2) and re.sub(r'#\d+', '#', o1) == re.sub(r'#\d+', '#', o2):
            for u, v in zip(n1, n2):
                if int(u) >= 1700: mp[int(u)][int(v)] += 1
lay = [(int(l.split()[0]), l.split()[2]) for l in open('layout_mine.txt') if l.split()[-1] != 'total' and l.split()[0].isdigit()]
def field(o):
    best = None
    for off, n in lay:
        if off <= o: best = (off, n)
    return '%s+%d' % (best[1], o - best[0]) if best else '?'
for u in sorted(mp):
    v, c = mp[u].most_common(1)[0]
    print('%6d -> %6d  (%+d) x%d  %s%s' % (u, v, v - u, c, field(u), '  AMBIG' if len(mp[u]) > 1 else ''))

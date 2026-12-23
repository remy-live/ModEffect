#!/usr/bin/env python3
"""digest.py prefix : one line a snapshot — when the picture changes, what the bands show
   (for timing studies: where a banner is, how far a foot cell is filled)"""
import sys, glob, hashlib, re
pre = sys.argv[1]
fs = sorted(glob.glob('o_%s.*.1.pbm' % pre), key=lambda f: [int(x) if x.isdigit() else x for x in re.split(r'(\d+)', f)])
last = None
for f in fs:
    L = open(f).read().split('\n')[2:66]
    h = hashlib.md5(''.join(L).encode()).hexdigest()[:6]
    ban = ''
    for y in range(12, 30):
        row = L[y]
        m = re.search(r'1{20,}', row[20:108])
        if m and L[y + 2][20 + m.start() + 2] == '1' and L[y + 1][20 + m.start() + 1] == '0':
            ban = 'box x%d..%d y%d' % (20 + m.start(), 20 + m.end() - 1, y); break
    lf = sum(L[58][x] == '1' for x in range(0, 63)); rf = sum(L[58][x] == '1' for x in range(64, 128))
    lrun = len(re.match(r'0?1*', L[58][:63]).group(0)); rrun = len(re.match(r'0?1*', L[58][64:]).group(0))
    top = sum(L[4][x] == '1' for x in range(128))
    name = f.split('.')[1]
    print('%-6s %s%s top%3d  L ink%2d run%2d  R ink%2d run%2d  %s' % (name, h, ' ' if h != last else '=', top, lf, lrun, rf, rrun, ban))
    last = h

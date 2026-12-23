#!/usr/bin/env python3
"""rg.py dir snap id x0 x1 y0 y1 [new] : a region of a snapshot of the reference (or of new), with rulers"""
import sys
d, n, i, x0, x1, y0, y1 = sys.argv[1], sys.argv[2], sys.argv[3], *map(int, sys.argv[4:8]); w = 'new' if len(sys.argv) > 8 else 'ref'
L = open('out/%s/o_%s.%s.%s.pbm' % (d, w, n, i)).read().split('\n')[2:66]
print('   ' + ''.join(str((x // 100) % 10) for x in range(x0, x1))); print('   ' + ''.join(str((x // 10) % 10) for x in range(x0, x1))); print('   ' + ''.join(str(x % 10) for x in range(x0, x1)))
for y in range(y0, y1): print('%2d %s' % (y, L[y][x0:x1].replace('0', '.').replace('1', '#')))

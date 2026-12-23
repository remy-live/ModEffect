#!/usr/bin/env python3
"""px.py run who snap [y0 y1] : a snapshot as text, with a ruler"""
import sys
run, who, n = sys.argv[1:4]; y0 = int(sys.argv[4]) if len(sys.argv) > 4 else 0; y1 = int(sys.argv[5]) if len(sys.argv) > 5 else 64
L = open('out/%s/o_%s.%s.1.pbm' % (run, who, n)).read().split('\n')[2:66]
print('   ' + ''.join(str((x // 10) % 10) if x % 10 == 0 else ' ' for x in range(128)))
for y in range(y0, y1): print('%2d ' % y + L[y][:128].replace('0', '.').replace('1', '#'))

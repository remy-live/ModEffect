"""asc.py run snap y0 y1 [new] : rows of a snapshot of the reference (or of the new build) as text"""
import sys
run, sn, y0, y1 = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]); who = 'new' if len(sys.argv) > 5 else 'ref'
A = open('out/%s/o_%s.%s.1.pbm' % (run, who, sn)).read().split('\n')[2:66]
for y in range(y0, y1): print('%2d %s' % (y, A[y].replace('0', '.').replace('1', '#')))

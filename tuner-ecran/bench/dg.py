"""dg.py run [snap] : the snapshots of a run that differ, each with the box its differences fit in; with a snap,
   the rows that differ, reference over new"""
import sys, glob, os
run = sys.argv[1]
def load(f): return open(f).read().split('\n')[2:]
if len(sys.argv) > 2:
    A = load('out/%s/o_ref.%s.1.pbm' % (run, sys.argv[2])); B = load('out/%s/o_new.%s.1.pbm' % (run, sys.argv[2]))
    for y, (a, b) in enumerate(zip(A, B)):
        if a != b: print('%2d R %s\n   N %s' % (y, a.replace('0', '.').replace('1', '#'), b.replace('0', '.').replace('1', '#')))
    sys.exit()
same = 0
for l in open(run + '.txt'):
    if not l.startswith('snap'): continue
    n = l.split()[1]; f = 'out/%s/o_ref.%s.1.pbm' % (run, n)
    if not os.path.exists(f): continue
    A = load(f); B = load(f.replace('o_ref', 'o_new'))
    pts = [(x, y) for y, (a, b) in enumerate(zip(A, B)) if a != b for x in range(min(len(a), len(b))) if a[x] != b[x]]
    if not pts: same += 1; continue
    print('%-14s %4d px  x %3d..%3d  y %2d..%2d' % (n, len(pts), min(p[0] for p in pts), max(p[0] for p in pts), min(p[1] for p in pts), max(p[1] for p in pts)))
print('identical', same)

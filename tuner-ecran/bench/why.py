"""why.py name [lines] : the first difference of out/<name> - the messages around it on both sides, and the gestures of the script up to there"""
import sys, difflib, os, re
n = sys.argv[1]; K = int(sys.argv[2]) if len(sys.argv) > 2 else 12; O = 'out/' + n
R = open(O + '/o_ref.hmi').read().split('\n'); N = open(O + '/o_new.hmi').read().split('\n')
i = next((i for i, (a, b) in enumerate(zip(R, N)) if a != b), min(len(R), len(N)))
if i >= len(R) and i >= len(N): print('messages identical'); 
else:
    print('first differing message, line', i)
    for j in range(max(0, i - 6), i): print('   ', R[j])
    for j in range(i, min(len(R), i + K)): print('  ref', R[j])
    for j in range(i, min(len(N), i + K)): print('  new', N[j])
t = 0.0; snapname = None
def first(X):
    for l in X[i:i + 40]:
        m = re.search(r'@([\d.]+)$', l)
        if m and '.' in m.group(1): return float(m.group(1))
    return 1e9
T = min(first(R), first(N))
hist = []
for l in open(O + '/ref.txt'):
    p = l.split()
    if p[0] == 'run': t += float(p[1])
    hist.append('%8.3f  %s' % (t, l.strip()))
    if t > T + 0.5: break
print('script up to %.2f s:' % T); print('\n'.join(hist[-(K + 6):]))

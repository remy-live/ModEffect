#!/usr/bin/env python3
"""bis.py script : which `set` lines of the first group make the sound differ (halving)"""
import sys, subprocess, re
L = open(sys.argv[1]).read().split('\n'); a = L.index('run 0.5') + 1; b = L.index('run 3.0')
sets = L[a:b]
def bad(sub):
    open('bis_t.txt', 'w').write('\n'.join(L[:a] + sub + ['run 1.8']) + '\n')
    o = subprocess.run(['./one.sh', 'bis_t.txt'], capture_output=True, text=True).stdout
    m = re.search(r'audio max diff ([0-9.e+-]+)', o); return float(m.group(1)) > 1e-5
keep = sets
assert bad(keep), 'no difference with the full set'
changed = True
while changed and len(keep) > 1:
    changed = False; n = max(1, len(keep) // 2)
    for i in range(0, len(keep), n):
        t = keep[:i] + keep[i + n:]
        if t and bad(t): keep = t; changed = True; break
    if not changed and n > 1:
        for i in range(len(keep)):
            t = keep[:i] + keep[i + 1:]
            if t and bad(t): keep = t; changed = True; break
print('\n'.join(keep))

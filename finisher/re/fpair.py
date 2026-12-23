#!/usr/bin/env python3
"""fpair.py mine_with_symbols.so reference_stripped.so [name ...]
   Pairs each function of mine with the most similar one of the reference (same mnemonic sequence
   first, then closest), and says how far apart they are. With names: prints the differences."""
import sys, difflib, pickle, os
import re
from funcs import functions, canon as _canon
def canon(f): return [re.sub(r' \+[0-9a-f]+$', ' +T', x) for x in _canon(f)]
mine = functions(sys.argv[1], True)
cache = sys.argv[2] + '.funcs.pkl'
if os.path.exists(cache): ref = pickle.load(open(cache, 'rb'))
else: ref = functions(sys.argv[2], False); pickle.dump(ref, open(cache, 'wb'))
rm = {n: [x[1] for x in f] for n, f in ref.items()}
want = sys.argv[3:]
rows = []
for n, f in mine.items():
    if want and n not in want: continue
    mn = [x[1] for x in f]; best = (0, None)
    for rn, r in rm.items():
        if not (0.6 * len(mn) <= len(r) <= 1.6 * len(mn) + 8): continue
        sm = difflib.SequenceMatcher(None, mn, r, autojunk=False)
        if sm.real_quick_ratio() < best[0] or sm.quick_ratio() < best[0]: continue
        q = sm.ratio()
        if q > best[0]: best = (q, rn)
    q, rn = best
    exact = rn is not None and canon(f) == canon(ref[rn])
    rows.append((n, len(f), rn, len(ref[rn]) if rn else 0, q, exact))
    if want and rn:
        a, b = canon(f), canon(ref[rn])
        for l in difflib.unified_diff(a, b, 'mine', 'ref', lineterm='', n=1): print(l)
for n, ln, rn, rl, q, ex in rows:
    print('%-34s %5d  %-10s %5d  %s' % (n, ln, rn, rl, 'IDENTICAL' if ex else '%.3f' % q))
print('identical: %d of %d' % (sum(1 for r in rows if r[5]), len(rows)))

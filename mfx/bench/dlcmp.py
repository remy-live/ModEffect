#!/usr/bin/env python3
"""dlcmp.py [new_prefix ref_prefix] : the display lists sent to the web page, snap by snap, new against reference;
   then the outputs themselves, block by block (the pace of the sending)."""
import sys, struct, difflib
from dl import lists, words, NOUT
a, b = (sys.argv[1:3] + ['o_new', 'o_ref'])[:2] if len(sys.argv) >= 3 else ('o_new', 'o_ref')
A, B = lists(a), lists(b); same = 0
for name in B:
    if A.get(name) == B[name]: same += 1; continue
    wa, wb = words(A.get(name, bytes(1024))), words(B[name])
    print('== %s' % name)
    for l in difflib.unified_diff(wb, wa, 'reference', 'new', lineterm='', n=1): print('   ' + l)
ra, rb = open(a + '.cv', 'rb').read(), open(b + '.cv', 'rb').read()
n = min(len(ra), len(rb)) // (4 * NOUT); first = None; bad = 0
for i in range(n):
    if ra[i*4*NOUT+8:i*4*NOUT+136] != rb[i*4*NOUT+8:i*4*NOUT+136]:
        bad += 1
        if first is None: first = i
print('lists identical at %d of %d snaps; scr outputs differ in %d of %d blocks%s' % (same, len(B), bad, n, '' if first is None else ' (first: block %d)' % first))

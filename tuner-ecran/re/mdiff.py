#!/usr/bin/env python3
"""mdiff.py mine.so mine_name ref_name : where two functions differ, by mnemonic only (registers and
   offsets move for nothing) - the stretches that do not line up, with their place in each."""
import sys, difflib, pickle, os
from funcs import functions
mine = functions(sys.argv[1], True)[sys.argv[2]]
ref_so = open('ref.txt').read().strip(); cache = ref_so + '.funcs.pkl'
ref = pickle.load(open(cache, 'rb'))[sys.argv[3]]
a = [x[1].split()[0] for x in mine]; b = [x[1].split()[0] for x in ref]
sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
eq = 0
for tag, i1, i2, j1, j2 in sm.get_opcodes():
    if tag == 'equal': eq += i2 - i1; continue
    print('%s mine %d..%d (%d)  ref %d..%d (%d)' % (tag, i1, i2, i2 - i1, j1, j2, j2 - j1))
print('equal', eq, 'of', len(a), len(b))

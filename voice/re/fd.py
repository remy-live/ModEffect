#!/usr/bin/env python3
"""fd.py name [context] : differences of one function, branch targets hidden (they only follow the length)"""
import sys, difflib, pickle, re
from funcs import functions, canon
mine = functions('../bench/new.so', True); ref = pickle.load(open('/home/claude/dw/voice-screen.lv2/voice-screen.so.funcs.pkl', 'rb'))
n = sys.argv[1]; ctx = int(sys.argv[2]) if len(sys.argv) > 2 else 2
rn = None
for l in open('pair.txt'):
    p = l.split()
    if p and p[0] == n: rn = p[2]
if len(sys.argv) > 3: rn = sys.argv[3]
def soft(c): return [re.sub(r' \+[0-9a-f]+$', ' +T', x) for x in c]
a, b = soft(canon(mine[n])), soft(canon(ref[rn]))
print(n, len(a), rn, len(b))
for l in difflib.unified_diff(a, b, 'mine', 'ref', lineterm='', n=ctx):
    if not l.startswith(('+++', '---')): print(l)

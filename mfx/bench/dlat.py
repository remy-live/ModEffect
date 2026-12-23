#!/usr/bin/env python3
"""dlat.py [block] : where the two streams of scr outputs first part (or at `block`), the lists as they then stand"""
import sys, struct, difflib
from dl import words, NOUT
def bufs(p, upto):
    raw = open(p, 'rb').read(); buf = bytearray(1024)
    for b in range(upto + 1):
        v = struct.unpack_from('<%df' % NOUT, raw, b * 4 * NOUT)
        for k in range(32):
            x = int(round(v[2 + k])) - 1
            if x >= 0 and x // 256 < 32: buf[(x // 256) * 32 + k] = x % 256
    return bytes(buf)
ra, rb = open('o_new.cv', 'rb').read(), open('o_ref.cv', 'rb').read()
n = min(len(ra), len(rb)) // (4 * NOUT)
if len(sys.argv) > 1: at = int(sys.argv[1])
else:
    at = next((i for i in range(n) if ra[i*4*NOUT+8:i*4*NOUT+136] != rb[i*4*NOUT+8:i*4*NOUT+136]), None)
    if at is None: print('identical'); sys.exit()
    at += 40     # let the list that parts arrive
print('block %d (%.2f s)' % (at, at * 128 / 48000.0))
for l in difflib.unified_diff(words(bufs('o_ref.cv', at)), words(bufs('o_new.cv', at)), 'reference', 'new', lineterm='', n=1): print('   ' + l[:100])

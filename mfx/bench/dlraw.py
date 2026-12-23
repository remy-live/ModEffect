#!/usr/bin/env python3
"""dlraw.py [n] : the first n blocks where the scr outputs part: output, index, byte (reference -> new)"""
import sys, struct
from dl import NOUT
ra, rb = open('o_new.cv', 'rb').read(), open('o_ref.cv', 'rb').read()
n = min(len(ra), len(rb)) // (4 * NOUT); left = int(sys.argv[1]) if len(sys.argv) > 1 else 6; prev = None
for i in range(n):
    a = struct.unpack_from('<%df' % NOUT, ra, i * 4 * NOUT)[2:34]; b = struct.unpack_from('<%df' % NOUT, rb, i * 4 * NOUT)[2:34]
    if a != b:
        d = [(k, (int(b[k]) - 1) // 256, (int(b[k]) - 1) % 256, (int(a[k]) - 1) // 256, (int(a[k]) - 1) % 256) for k in range(32) if a[k] != b[k]]
        if d != prev:
            print('block %d (%.2f s):' % (i, i * 128 / 48000.0), ' '.join('scr%02d ref[%d]=%d new[%d]=%d' % x for x in d[:6]), '...' if len(d) > 6 else '')
            prev = d; left -= 1
            if not left: break

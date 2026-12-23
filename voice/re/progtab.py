#!/usr/bin/env python3
"""progtab.py : the program table (73 x 38 floats) and the program switches (73 x 13), in the B9 build and in the B21"""
import struct, sys, re
src = open('../work/src/programs.h').read()
a = src.index('static const float program_value'); row1 = re.search(r'\{([^{}]*)\}', src[src.index('{', a) + 1:]).group(1)
vals = [float(x.strip().rstrip('f')) for x in row1.split(',') if x.strip()]
key = struct.pack('<%df' % len(vals), *vals)
out = {}
for nm, p in (('b9', '../bench/b9.so'), ('b21', '/home/claude/dw/voice-screen.lv2/voice-screen.so')):
    b = open(p, 'rb').read(); i = b.find(key[:40])
    print(nm, 'table at', hex(i), 'second match', b.find(key[:40], i + 1))
    out[nm] = struct.unpack('<%df' % (73 * 38), b[i:i + 73 * 38 * 4])
d = [(k // 38, k % 38, x, y) for k, (x, y) in enumerate(zip(out['b9'], out['b21'])) if x != y]
print('cells differing:', len(d)); print(d[:20])

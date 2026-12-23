#!/usr/bin/env python3
"""dl.py prefix [snap...] : the display list sent on scr00..31, as it stands at each snap, in words.
   prefix.cv holds the control outputs of every block; prefix.hmi says at which sample each snap fell."""
import sys, struct, re
NOUT = 35; SCR0 = 2; BL = 128
def lists(prefix):
    raw = open(prefix + '.cv', 'rb').read(); nb = len(raw) // (4 * NOUT)
    snaps = [(m.group(1), int(m.group(2))) for m in re.finditer(r'--- snap (\S+) @(\d+)', open(prefix + '.hmi').read())]
    buf = bytearray(1024); out = {}; b = 0
    for name, at in snaps:
        while b < nb and (b + 1) * BL <= at:
            v = struct.unpack_from('<%df' % NOUT, raw, b * 4 * NOUT)
            for k in range(32):
                x = int(round(v[SCR0 + k])) - 1
                if x >= 0 and x // 256 < 32: buf[(x // 256) * 32 + k] = x % 256
            b += 1
        out[name] = bytes(buf)
    return out
def words(b):
    n = b[0] | b[1] << 8; a = c = 0
    if not 0 < n <= 1020: return ['(no list)']
    for i in range(4, 4 + n): a = (a + b[i]) % 255; c = (c + a) % 255
    L = [] if (a, c) == (b[2], b[3]) else ['(checksum wrong: list in flight)']
    i = 4; end = 4 + n
    while i < end:
        op = b[i]
        if op == 1: L.append('rect %d %d %d %d ink%d' % tuple(b[i+1:i+6])); i += 6
        elif op == 2:
            m = b[i+5]; L.append('text f%d ink%d %d %d "%s"' % (b[i+1], b[i+2], b[i+3] - 64, b[i+4] - 64, b[i+6:i+6+m].decode('latin1'))); i += 6 + m
        elif op == 3: L.append('dots %s %d %d len %d' % ('v' if b[i+1] else 'h', b[i+2] - 64, b[i+3] - 64, b[i+4])); i += 5
        elif op == 4: L.append('circle %d %d r%d dash%d' % (b[i+1] - 64, b[i+2] - 64, b[i+3], b[i+4])); i += 5
        elif op == 5: L.append('arc %d %d r%d k%d dash%d' % (b[i+1] - 64, b[i+2] - 64, b[i+3], b[i+4], b[i+5])); i += 6
        else: L.append('?? op %d' % op); break
    return L
if __name__ == '__main__':
    d = lists(sys.argv[1])
    for name in (sys.argv[2:] or d):
        print('== %s' % name); print('\n'.join(words(d[name])))

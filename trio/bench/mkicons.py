#!/usr/bin/env python3
"""mkicons.py > ../work/src/trio-icons.h : the sixteen instrument drawings, read off the screens of the B47
   (run gal_i : the solo page, one instrument a snapshot, drawn around (22, 36))"""
import sys
W, H, CX, CY = 45, 31, 22, 36
names = []
def grid(run, snap):
    L = open('out/%s/o_ref.%s.1.pbm' % (run, snap)).read().split('\n')[2:66]
    return [[int(ch) for ch in row[:128]] for row in L]
out = []
kit = 'KICK,KICK AC,STOMP,SNARE,RIM,SIDESTK,SLAP,TAMB,TAMB 2,MARACA,HAT,HATLOFI,COWBELL,CRASH,CLAP,FINGERS'.split(',')
box = []
for i in range(16):
    g = grid('gal_i', 'i%02d' % i)
    rows = []
    xs = []; ys = []
    for y in range(CY - H // 2, CY + H // 2 + 1):
        bits = g[y][CX - W // 2: CX + W // 2 + 1]
        for x, b in enumerate(bits):
            if b: xs.append(x); ys.append(y - (CY - H // 2))
        v = 0
        for b in bits: v = (v << 1) | b
        v <<= 48 - W
        rows.append(v)
    box.append((min(xs), max(xs), min(ys), max(ys)))
    out.append((kit[i], rows))
print('/* TRIO -- the sixteen instruments, drawn. %d x %d, the left pixel in the high bit of the' % (W, H))
print('   first byte, six bytes a row; the middle of the drawing is its pixel (%d, %d).' % (W // 2, H // 2))
print('   Made by bench/mkicons.py from the screens of build 47 - not written by hand. */')
print('#ifndef TRIO_ICONS_H\n#define TRIO_ICONS_H\n#include <stdint.h>\n')
print('#define TI_W %d\n#define TI_H %d\n#define TI_ROWB 6\n' % (W, H))
print('static const uint8_t TRIO_ICON[16][TI_H * TI_ROWB] = {')
for nm, rows in out:
    print('  { /* %s */' % nm)
    for k in range(0, H, 4):
        print('    ' + ' '.join(','.join('0x%02x' % ((v >> (40 - 8 * j)) & 255) for j in range(6)) + ',' for v in rows[k:k + 4]))
    print('  },')
print('};\n\n#endif /* TRIO_ICONS_H */')
print(box, file=sys.stderr)

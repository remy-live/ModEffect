#!/usr/bin/env python3
"""sheet.py run ref|new|both out.png [cols] [from to] : contact sheet of the snapshots of a run, in the order of the script, 3x, named"""
import sys, re
from PIL import Image, ImageDraw
run, who, dst = sys.argv[1:4]; cols = int(sys.argv[4]) if len(sys.argv) > 4 else 4
names = [l.split()[1] for l in open('out/%s/ref.txt' % run) if l.startswith('snap')]
if len(sys.argv) > 6: names = names[int(sys.argv[5]):int(sys.argv[6])]
whos = ['ref', 'new'] if who == 'both' else [who]
S = 3; W, H = 128 * S + 8, 64 * S + 16
def img(w, n):
    L = open('out/%s/o_%s.%s.1.pbm' % (run, w, n)).read().split('\n')[2:66]
    im = Image.new('L', (128, 64), 255)
    for y, row in enumerate(L):
        for x, c in enumerate(row[:128]):
            if c == '1': im.putpixel((x, y), 0)
    return im.resize((128 * S, 64 * S), Image.NEAREST)
items = [(w, n) for n in names for w in whos]
sheet = Image.new('RGB', (cols * W, ((len(items) + cols - 1) // cols) * H), (40, 40, 40)); d = ImageDraw.Draw(sheet)
for k, (w, n) in enumerate(items):
    x0, y0 = (k % cols) * W + 4, (k // cols) * H + 12
    sheet.paste(img(w, n), (x0, y0)); d.text((x0, y0 - 11), n + (' ' + w if who == 'both' else ''), fill=(255, 220, 0))
sheet.save(dst)

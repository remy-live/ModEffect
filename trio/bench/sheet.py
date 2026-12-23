#!/usr/bin/env python3
"""sheet.py prefix out.png [cols] : contact sheet of the snapshots o_<prefix>.*.pbm, 3x, named"""
import sys, glob
from PIL import Image, ImageDraw
fs = sorted(glob.glob('o_%s.*.pbm' % sys.argv[1])); cols = int(sys.argv[3]) if len(sys.argv) > 3 else 3
S = 3; W, H = 128 * S + 8, 64 * S + 16
sheet = Image.new('RGB', (cols * W, ((len(fs) + cols - 1) // cols) * H), (40, 40, 40)); d = ImageDraw.Draw(sheet)
for k, f in enumerate(fs):
    L = open(f).read().split('\n')[2:66]
    im = Image.new('L', (128, 64), 255)
    for y, row in enumerate(L):
        for x, c in enumerate(row[:128]):
            if c == '1': im.putpixel((x, y), 0)
    x0, y0 = (k % cols) * W + 4, (k // cols) * H + 12
    sheet.paste(im.resize((128 * S, 64 * S), Image.NEAREST), (x0, y0))
    d.text((x0, y0 - 11), f.split('.')[1] + '.' + f.split('.')[2], fill=(255, 220, 0))
sheet.save(sys.argv[2])

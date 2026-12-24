"""sheet.py out.png run [which=ref|new] [cols] : every snapshot of a run on one sheet, in script order, 2x, named"""
import sys, re
from PIL import Image, ImageDraw
run = sys.argv[2]; which = sys.argv[3] if len(sys.argv) > 3 else 'ref'; cols = int(sys.argv[4]) if len(sys.argv) > 4 else 5
names = [l.split()[1] for l in open(run + '.txt') if l.startswith('snap')]
def img(f):
    try: L = open(f).read().split('\n')
    except OSError: return None
    w, h = map(int, L[1].split()); im = Image.new('L', (w, h), 255)
    for y, r in enumerate(L[2:2 + h]):
        for x, c in enumerate(r[:w]):
            if c == '1': im.putpixel((x, y), 0)
    return im
S = 2; cw, ch = 128 * S + 8, 64 * S + 20
sh = Image.new('L', (cols * cw, ((len(names) + cols - 1) // cols) * ch), 90); d = ImageDraw.Draw(sh)
for k, n in enumerate(names):
    im = img('out/%s/o_%s.%s.1.pbm' % (run, which, n)); x, y = (k % cols) * cw + 4, (k // cols) * ch
    d.text((x, y + 2), n, fill=255)
    if im: sh.paste(im.resize((im.width * S, im.height * S)), (x, y + 16))
sh.save(sys.argv[1])

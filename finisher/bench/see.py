"""see.py out.png run:snap.id ... : for each, the reference's screen, the new one, and where they differ (3x)"""
import sys
from PIL import Image
def img(f):
    try: L = open(f).read().split('\n')[2:66]
    except OSError: return Image.new('L', (128, 64), 128)
    im = Image.new('L', (128, 64), 255)
    for y, r in enumerate(L):
        for x, c in enumerate(r[:128]):
            if c == '1': im.putpixel((x, y), 0)
    return im
items = sys.argv[2:]; S = 3
sh = Image.new('L', (3 * 134 * S, len(items) * 70 * S), 90)
for k, it in enumerate(items):
    run, sn = it.split(':')
    a = img('out/%s/o_ref.%s.pbm' % (run, sn)); b = img('out/%s/o_new.%s.pbm' % (run, sn))
    d = Image.new('L', (128, 64), 255)
    for y in range(64):
        for x in range(128):
            if a.getpixel((x, y)) != b.getpixel((x, y)): d.putpixel((x, y), 0)
    for j, im in enumerate((a, b, d)): sh.paste(im.resize((128 * S, 64 * S)), (j * 134 * S + 9, k * 70 * S + 9))
sh.save(sys.argv[1])

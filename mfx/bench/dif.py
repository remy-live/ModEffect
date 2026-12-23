import sys
from PIL import Image
a=Image.open('o_new.%s.pbm'%sys.argv[1]).convert('1'); b=Image.open('o_ref.%s.pbm'%sys.argv[1]).convert('1')
pts=[(x,y) for y in range(64) for x in range(128) if a.getpixel((x,y))!=b.getpixel((x,y))]
if not pts: print('same'); sys.exit()
x0=max(0,min(p[0] for p in pts)-2); x1=min(128,max(p[0] for p in pts)+3)
if x1-x0>60: x1=x0+60
print('x0=%d'%x0)
for y in sorted(set(p[1] for p in pts)):
    r=lambda im:''.join('#' if im.getpixel((x,y))==0 else '.' for x in range(x0,x1))
    print('%2d %s | %s'%(y,r(a),r(b)))

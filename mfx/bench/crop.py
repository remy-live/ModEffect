import sys
from PIL import Image
im=Image.open(sys.argv[1]).convert('1'); y0,y1=int(sys.argv[2]),int(sys.argv[3])
pts=[(x,y) for y in range(y0,y1) for x in range(128) if im.getpixel((x,y))==0]
if not pts: print('empty'); sys.exit()
x0=min(p[0] for p in pts); x1=max(p[0] for p in pts); ya=min(p[1] for p in pts); yb=max(p[1] for p in pts)
print('x0=%d x1=%d y0=%d y1=%d'%(x0,x1,ya,yb))
for y in range(ya,yb+1): print(''.join('#' if im.getpixel((x,y))==0 else '.' for x in range(x0,x1+1)))

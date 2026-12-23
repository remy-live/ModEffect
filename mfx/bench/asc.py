import sys
from PIL import Image
im=Image.open(sys.argv[1]).convert('1'); y0,y1=int(sys.argv[2]),int(sys.argv[3]); x0=int(sys.argv[4]) if len(sys.argv)>4 else 0; x1=int(sys.argv[5]) if len(sys.argv)>5 else 128
for y in range(y0,y1): print('%2d '%y+''.join('#' if im.getpixel((x,y))==0 else '.' for x in range(x0,x1)))

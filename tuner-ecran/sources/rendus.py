#!/usr/bin/env python3
"""rendus/*.pbm -> PNG at x4 with pixel grid, plus one contact sheet."""
import glob, os
from PIL import Image, ImageDraw
S=4; ON=(233,238,247); OFF=(7,9,13)
files=sorted(glob.glob('rendus/*.pbm')); tiles=[]
for f in files:
    rows=open(f).read().split('\n')[2:66]
    im=Image.new('RGB',(128*S,64*S),OFF); d=ImageDraw.Draw(im)
    for y,r in enumerate(rows):
        for x,c in enumerate(r):
            if c=='1': d.rectangle([x*S,y*S,x*S+S-2,y*S+S-2],fill=ON)
    im.save(f[:-4]+'.png'); tiles.append((os.path.basename(f)[:-4],im))
cols=2; pad=16; th=64*S+28
sheet=Image.new('RGB',(cols*(128*S+pad)+pad,((len(tiles)+1)//2)*th+pad),(22,24,28)); d=ImageDraw.Draw(sheet)
for i,(n,im) in enumerate(tiles):
    x=pad+(i%cols)*(128*S+pad); y=pad+(i//cols)*th
    sheet.paste(im,(x,y)); d.text((x,y+64*S+6),n,fill=(200,205,215))
sheet.save('rendus/planche.png'); print(len(tiles),'renders')

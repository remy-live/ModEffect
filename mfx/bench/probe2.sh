#!/bin/sh
# probe2.sh script [lib] : as probe.sh, but a photo every 3 blocks (0.008 s) - when the first screen changes
B="$(cd "$(dirname "$0")" && pwd)"; L=${2:-/home/claude/dw/mfx-screen.lv2/mfx-screen.so}; O=$B/out/probe; mkdir -p $O; find $O -name 'o_*' -delete
python3 - "$1" > $O/s.txt <<'PY'
import sys
k=0
for l in open(sys.argv[1]):
    p=l.split()
    if not p or p[0]=='snap': continue
    if p[0]=='run':
        t=round(float(p[1])*1000)
        while t>0:
            d=min(8,t); print('run %g'%(d/1000)); k+=d; print('snap p%07d'%k); t-=d
    else: print(l.strip())
PY
cd $O; HMITIME=1 CAPS=0 qemu-aarch64 -L /usr/aarch64-linux-gnu $B/dbench2 $L $B/p77n.txt 223 o_x < s.txt 2>/dev/null
python3 - <<'PY'
import glob,hashlib
prev=None
for f in sorted(glob.glob('o_x.p*.1.pbm')):
    h=hashlib.md5(open(f,'rb').read()).hexdigest()[:6]
    if h!=prev: print('%.3f'%(int(f[5:12])/1000), h, end='; '); prev=h
print()
PY

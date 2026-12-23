#!/bin/sh
# probe.sh script [lib] : one build alone on a script; prints when its first screen changes (to 0.02 s) and every message
# the script is given without snaps: one is taken every 0.02 s
B="$(cd "$(dirname "$0")" && pwd)"; L=${2:-/home/claude/dw/mfx-screen.lv2/mfx-screen.so}; O=$B/out/probe; mkdir -p $O; find $O -name 'o_*' -delete
python3 - "$1" > $O/s.txt <<'PY'
import sys
k=0
for l in open(sys.argv[1]):
    p=l.split()
    if not p or p[0]=='snap': continue
    if p[0]=='run':
        t=float(p[1])
        while t>1e-9:
            d=min(0.02,t); print('run %g'%d); k+=1; print('snap p%05d'%k); t-=d
    else: print(l.strip())
PY
cd $O; HMITIME=1 CAPS=0 qemu-aarch64 -L /usr/aarch64-linux-gnu $B/dbench2 $L $B/p77n.txt 223 o_x < s.txt 2>/dev/null
python3 - <<'PY'
import glob,hashlib
prev=None
for i,f in enumerate(sorted(glob.glob('o_x.p*.1.pbm'))):
    h=hashlib.md5(open(f,'rb').read()).hexdigest()[:6]
    if h!=prev: print('screen %s at %.2f s'%(h,int(f[5:10])*0.02)); prev=h
PY
grep -v snap o_x.hmi | grep -v '^ledb\|^$' | tail -${N:-12}

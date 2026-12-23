#!/bin/sh
# fxaudioA.sh : each effect of MFX Acoustic held on for 3 s (amp off unless it is the one), newA.so against the B32:
# the gain that best maps the reference onto the new sound, and what is left
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/mfx-acoustic-screen.lv2/mfx-acoustic-screen.so
for fx in 0:none 4:drive 6:chorus 7:delay 27:solo 31:trem 49:octave 56:amp 73:reverb; do
  p=${fx%%:*}; if [ $p = 56 ]; then printf "run 4\n" > /tmp/fx.txt; elif [ $p = 0 ]; then printf "run 1\nset 56 0\nrun 4\n" > /tmp/fx.txt; else printf "run 1\nset 56 0\nrun 1\nset $p 1\nrun 3.05\n" > /tmp/fx.txt; fi
  $Q ./dbench $R pA32.txt 223 o_ref < /tmp/fx.txt; $Q ./dbench ./newA.so pA32.txt 223 o_new < /tmp/fx.txt
  printf "%-8s " ${fx##*:}; python3 - <<'PY'
import numpy as np
a=np.fromfile('o_new.raw',dtype='<f4'); b=np.fromfile('o_ref.raw',dtype='<f4'); n=min(len(a),len(b)); s=n-48000
x=a[s:n]; y=b[s:n]; g=(x@y)/(y@y) if y@y else 0
print('gain new/ref %.6f  left over %.2e  (whole run: max diff %.2e)'%(g,np.abs(x-g*y).max(),np.abs(a[:n]-b[:n]).max()))
PY
done

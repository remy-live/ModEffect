#!/bin/sh
# fxaudio.sh : each effect held on for 3 s, new.so against the B77 — the sound only
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/mfx-screen.lv2/mfx-screen.so
for fx in 4:drive 5:fuzz 6:chorus 7:delay 27:solo 31:trem 49:octave 56:amp 73:reverb; do
  p=${fx%%:*}; printf "run 1\nset $p 1\nrun 3.05\nset $p 0\nrun 1\n" > /tmp/fx.txt
  $Q ./dbench $R p77.txt 223 o_ref < /tmp/fx.txt; $Q ./dbench ./new.so p77.txt 223 o_new < /tmp/fx.txt
  printf "%-8s " ${fx##*:}; python3 cmp.py 2>/dev/null | sed -n 1p
done

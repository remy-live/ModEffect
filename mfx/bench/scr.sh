#!/bin/sh
# scr.sh script... : the screens (and the rest) of new.so against the B77, one line a script
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/mfx-screen.lv2/mfx-screen.so
for f in "$@"; do rm -f o_new.* o_ref.*
  $Q ./dbench $R p77.txt 223 o_ref < $f || echo REF CRASH; $Q ./dbench ./new.so p77.txt 223 o_new < $f || echo NEW CRASH
  printf "%-8s " "$(basename $f .txt)"; python3 cmp.py | tr '\n' ' ' | cut -c1-${W:-230}; echo; done

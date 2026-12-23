#!/bin/sh
# scrA.sh script... : newA.so against the installed MFX Acoustic B32
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/mfx-acoustic-screen.lv2/mfx-acoustic-screen.so
for f in "$@"; do rm -f o_new.* o_ref.*
  $Q ./dbench $R pA32.txt 223 o_ref < $f || echo REF CRASH; $Q ./dbench ./newA.so pA32.txt 223 o_new < $f || echo NEW CRASH
  printf "%-8s " "$(basename $f .txt)"; python3 cmp.py | tr '\n' ' ' | cut -c1-${W:-230}; echo; done

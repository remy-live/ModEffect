#!/bin/sh
# fz.sh script... : new.so against the B77 with everything compared and timed - sound, screens at each snap, every
# message with its instant, every band sent to the screen, every control output block by block. In out/<name>/.
B="$(cd "$(dirname "$0")" && pwd)"; Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=${REF:-/home/claude/dw/mfx-screen.lv2/mfx-screen.so}; P=${PORTS:-p77n.txt}
for f in "$@"; do n="$(basename $f .txt)"; O="$B/out/$n"; mkdir -p "$O"; f="$(cd "$(dirname "$f")" && pwd)/$n.txt"; ( cd "$O"; find . -name 'o_*' -delete
  DRAWLOG=1 HMITIME=1 CAPS=${CAPS:-0} $Q $B/dbench2 $R $B/$P 223 o_ref < $f 2> d_ref.txt || echo REF CRASH
  DRAWLOG=1 HMITIME=1 CAPS=${CAPS:-0} $Q $B/dbench2 ${NEW:-$B/new.so} $B/$P 223 o_new < $f 2> d_new.txt || echo NEW CRASH
  printf "%-8s " "$n"; python3 $B/cmp2.py | tr '\n' ' ' | cut -c1-${W:-260}; echo ); done

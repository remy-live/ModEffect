#!/bin/sh
# dr.sh script : every picture band each build sends (when, where, how big), compared
B="$(cd "$(dirname "$0")" && pwd)"; Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/voice-screen.lv2/voice-screen.so
n=$(basename $1 .txt); O=$B/out/dr_$n; rm -rf $O; mkdir -p $O/br $O/bn; python3 $B/tr.py $B/p21.txt < $1 > $O/s.txt; cd $O; rm -f /data/remy/voice-screen-slots.bin
DRAWLOG=1 BUNDLE=$O/br SING=1 $Q $B/dbench $R $B/p21.txt 174 o_ref < s.txt 2> d_ref.txt; rm -f /data/remy/voice-screen-slots.bin
DRAWLOG=1 BUNDLE=$O/bn SING=1 $Q $B/dbench $B/new.so $B/p21.txt 174 o_new < s.txt 2> d_new.txt; rm -f /data/remy/voice-screen-slots.bin
printf "%-8s sends ref %s new %s, " $n $(wc -l < d_ref.txt) $(wc -l < d_new.txt); cmp -s d_ref.txt d_new.txt && echo identical || { echo DIFFERENT; diff d_ref.txt d_new.txt | head -${N:-8}; }

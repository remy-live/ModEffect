#!/bin/sh
# one.sh script : new.so against the B21 for one script, in out/<name>/ ; prints one line
B="$(cd "$(dirname "$0")" && pwd)"; f="$1"; n="$(basename $f .txt)"; O="$B/out/$n"; rm -rf "$O"; mkdir -p "$O/br" "$O/bn"
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/voice-screen.lv2/voice-screen.so; PN="$(cat $B/.pn)"; NN=$(wc -l < $B/$PN)
python3 $B/tr.py $B/${PORTS:-p21.txt} < $f > $O/ref.txt; python3 $B/tr.py $B/$PN < $f > $O/new.txt
cd $O
# one after the other: on a machine with /data both builds keep their favourites in the same file
F=/data/remy/voice-screen-slots.bin; rm -f $F
DRAWLOG=1 BUNDLE=$O/br SING=1 $Q $B/dbench $R $B/${PORTS:-p21.txt} ${NP:-174} o_ref < ref.txt 2> d_ref.txt || echo REF CRASH
[ -f $F ] && mv $F $O/br/data-slots.bin
DRAWLOG=1 BUNDLE=$O/bn SING=1 $Q $B/dbench ${NEW:-$B/new.so} $B/$PN $NN o_new < new.txt 2> d_new.txt || echo NEW CRASH
[ -f $F ] && mv $F $O/bn/data-slots.bin
printf "%-8s " "$n"; python3 $B/cmp.py | tr '\n' ' ' | cut -c1-${W:-230}; echo

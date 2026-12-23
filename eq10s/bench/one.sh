#!/bin/sh
# one.sh script : new.so (or $NEW) against the B34 for one script, in out/<name>/ ; prints one line
B="$(cd "$(dirname "$0")" && pwd)"; f="$1"; n="$(basename $f .txt)"; O="$B/out/$n"; rm -rf "$O"; mkdir -p "$O/br" "$O/bn"
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/eq10s.lv2/eq10s.so; PN="$(cat $B/.pn)"; NN=$(wc -l < $B/$PN)
python3 $B/tr.py $B/${PORTS:-p34.txt} < $f > $O/ref.txt; python3 $B/tr.py $B/$PN < $f > $O/new.txt
cd $O
export HMITIME=1; export CAPS=${CAPS:-0}   # what a control says it can show: 0, as the Dwarf sends it, is read as "everything"
# the memories live in /data/remy when /data is there (as on the Dwarf): each run starts without the file and keeps its own
M=/data/remy/eq10s-memories.bin
rm -f $M; DRAWLOG=1 BUNDLE=$O/br $Q $B/dbench $R $B/${PORTS:-p34.txt} ${NP:-79} o_ref < ref.txt 2> d_ref.txt || echo REF CRASH; [ -f $M ] && mv $M mem_ref.bin
rm -f $M; DRAWLOG=1 BUNDLE=$O/bn $Q $B/dbench ${NEW:-$B/new.so} $B/$PN $NN o_new < new.txt 2> d_new.txt || echo NEW CRASH; [ -f $M ] && mv $M mem_new.bin
printf "%-8s " "$n"; python3 $B/cmp.py | tr '\n' ' ' | cut -c1-${W:-230}; [ -f mem_ref.bin ] && { cmp -s mem_ref.bin mem_new.bin && printf "memories identical" || printf "MEMORIES DIFFER"; }; echo

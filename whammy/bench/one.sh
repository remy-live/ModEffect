#!/bin/sh
# one.sh script : new.so (or $NEW) against the B20 for one script, in out/<name>/ ; prints one line
B="$(cd "$(dirname "$0")" && pwd)"; f="$1"; n="$(basename $f .txt)"; O="$B/out/$n"; rm -rf "$O"; mkdir -p "$O/br" "$O/bn"
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/stage-whammy.lv2/whammy.so; PN="$(cat $B/.pn)"; NN=$(wc -l < $B/$PN)
python3 $B/tr.py $B/${PORTS:-p20.txt} < $f > $O/ref.txt; python3 $B/tr.py $B/$PN < $f > $O/new.txt
cd $O
export HMITIME=1; export CAPS=${CAPS:-255}   # what a control says it can show: 0, as the Dwarf sends it, is read as "everything"
DRAWLOG=1 BUNDLE=$O/br $Q $B/dbench $R $B/${PORTS:-p20.txt} ${NP:-44} o_ref < ref.txt 2> d_ref.txt || echo REF CRASH
DRAWLOG=1 BUNDLE=$O/bn $Q $B/dbench ${NEW:-$B/new.so} $B/$PN $NN o_new < new.txt 2> d_new.txt || echo NEW CRASH
printf "%-8s " "$n"; python3 $B/cmp.py | tr '\n' ' ' | cut -c1-${W:-230}; echo

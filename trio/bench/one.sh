#!/bin/sh
# one.sh script : new.so (or $NEW) against the B47 for one script, in out/<name>/ ; prints one line
B="$(cd "$(dirname "$0")" && pwd)"; f="$1"; n="$(basename $f .txt)"; O="$B/out/$n"; rm -rf "$O"; mkdir -p "$O/br" "$O/bn"
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/trio-ecran.lv2/trio.so; PN="$(cat $B/.pn)"; NN=$(wc -l < $B/$PN)
python3 $B/tr.py $B/${PORTS:-p47.txt} < $f > $O/ref.txt; python3 $B/tr.py $B/$PN < $f > $O/new.txt
cd $O
export CAPS=${CAPS:-0}   # what a control says it can show: 0, as the Dwarf sends it, is read as "everything" (TRIO writes only what is announced)
# one after the other: on a machine with /data both builds keep their favourites in the same file
F=/data/remy/trio-none; rm -f $F
DRAWLOG=1 BUNDLE=$O/br $Q $B/dbench $R $B/${PORTS:-p47.txt} ${NP:-187} o_ref < ref.txt 2> d_ref.txt || echo REF CRASH
[ -f $F ] && mv $F $O/br/data-slots.bin
DRAWLOG=1 BUNDLE=$O/bn $Q $B/dbench ${NEW:-$B/new.so} $B/$PN $NN o_new < new.txt 2> d_new.txt || echo NEW CRASH
[ -f $F ] && mv $F $O/bn/data-slots.bin
printf "%-8s " "$n"; python3 $B/cmp.py | tr '\n' ' ' | cut -c1-${W:-230}; echo

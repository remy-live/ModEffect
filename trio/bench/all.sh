#!/bin/sh
# all.sh [lib.so] : the whole battery against build 47 - the galleries, then the random sessions.
# Without argument: new.so (build.sh). Two at a time; a line a run, "ALL IDENTICAL" or the count at the end.
cd "$(dirname "$0")"; [ -n "$1" ] && export NEW="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
python3 gen_a.py; python3 gen_sel.py; python3 gen_gal.py; python3 gen_gal2.py; python3 gen_b.py; python3 gen_sync.py; python3 gen_alone.py
SEEDS="1 2 3 5 6 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 30 31 32 33 34 35 36 37 38 39 40 41"
for s in $SEEDS; do python3 gen_fz.py $s; done
L="a1 s1 sel0 sel1 sel2 gal_i gal_p gal_q gal_r gal_f gal_s gal_j gal_n gal_g gal_m sy_m sy_c sy_x sy_a"; for s in $SEEDS; do L="$L fz$s"; done
half() { for n in "$@"; do HMITIME=1 W=400 ./one.sh $n.txt | grep -v '^$'; done; }
A=""; B=""; k=0; for n in $L; do if [ $((k % 2)) = 0 ]; then A="$A $n"; else B="$B $n"; fi; k=$((k + 1)); done
half $A > out/all_a.log 2>&1 & half $B > out/all_b.log 2>&1; wait
cat out/all_a.log out/all_b.log | sort > out/all.log; cat out/all.log | cut -c1-${COLS:-170}
n=$(wc -l < out/all.log); ok=$(grep -c 'audio max diff 0.00e+00 .* differing 0: .* diff lines 0 .*sends ref [0-9]* new [0-9]* identical .* blocks identical' out/all.log)
[ "$n" = "$ok" ] && echo "ALL IDENTICAL: $n runs" || echo "$ok of $n runs identical"

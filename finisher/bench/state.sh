#!/bin/sh
# state.sh : what each build stores (st_save), then each reading the other's (st_load) - the two files, then the screens and messages after reading
B="$(cd "$(dirname "$0")" && pwd)"; O="$B/out/state"; rm -rf "$O"; mkdir -p "$O/r" "$O/n"
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/finisher.lv2/finisher.so; N=${NEW:-$B/new.so}; PN="$(cat $B/.pn)"; NN=$(wc -l < $B/$PN)
export HMITIME=1 CAPS=0
for s in st_save st_load; do python3 $B/tr.py $B/p14.txt < $B/$s.txt > $O/$s.r.txt; python3 $B/tr.py $B/$PN < $B/$s.txt > $O/$s.n.txt; done
(cd $O/r && mkdir -p b && BUNDLE=$O/r/b $Q $B/dbench $R $B/p14.txt 74 o < $O/st_save.r.txt 2>/dev/null)
(cd $O/n && mkdir -p b && BUNDLE=$O/n/b $Q $B/dbench $N $B/$PN $NN o < $O/st_save.n.txt 2>/dev/null)
cmp $O/r/state.txt $O/n/state.txt && echo "stored: identical ($(wc -l < $O/r/state.txt) properties)"
cmp -s $O/r/b/favorites.bin $O/n/b/favorites.bin 2>/dev/null; ls $O/r/b $O/n/b | tr '\n' ' '; echo
for who in r n; do for from in r n; do
  d=$O/${who}_reads_$from; mkdir -p $d/b; cp $O/$from/state.txt $d/; cp -r $O/$from/b/. $d/b/ 2>/dev/null
  if [ $who = r ]; then (cd $d && BUNDLE=$d/b $Q $B/dbench $R $B/p14.txt 74 o < $O/st_load.r.txt 2>/dev/null); else (cd $d && BUNDLE=$d/b $Q $B/dbench $N $B/$PN $NN o < $O/st_load.n.txt 2>/dev/null); fi
done; done
for from in r n; do a=$O/r_reads_$from; b=$O/n_reads_$from; ok=1
  for f in $(cd $a && ls o.*); do cmp -s $a/$f $b/$f || { ok=0; echo "  reading $from's: $f differs"; }; done
  [ $ok = 1 ] && echo "reading $from's state: both builds identical ($(ls $a | grep -c pbm) screens, messages, sound, outputs)"; done
cmp -s $O/r_reads_r/o.hmi $O/r_reads_n/o.hmi && echo "the B14 reads either file the same"

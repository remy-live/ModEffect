#!/bin/sh
# state.sh : what each build stores (st_save: the state property and the memories file), then each reading the other's
# (st_load, started without a memories file so that the state is what brings them back)
B="$(cd "$(dirname "$0")" && pwd)"; O="$B/out/state"; rm -rf "$O"; mkdir -p "$O/r" "$O/n"
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/eq10s.lv2/eq10s.so; N=${NEW:-$B/new.so}; PN="$(cat $B/.pn)"; NN=$(wc -l < $B/$PN)
M=/data/remy/eq10s-memories.bin
export HMITIME=1 CAPS=0
for s in st_save st_load; do python3 $B/tr.py $B/p34.txt < $B/$s.txt > $O/$s.r.txt; python3 $B/tr.py $B/$PN < $B/$s.txt > $O/$s.n.txt; done
rm -f $M; (cd $O/r && BUNDLE=$O/r $Q $B/dbench $R $B/p34.txt 79 o < $O/st_save.r.txt 2>/dev/null); mv $M $O/r/mem.bin
rm -f $M; (cd $O/n && BUNDLE=$O/n $Q $B/dbench $N $B/$PN $NN o < $O/st_save.n.txt 2>/dev/null); mv $M $O/n/mem.bin
cmp $O/r/state.txt $O/n/state.txt && echo "state stored: identical ($(wc -l < $O/r/state.txt) property, $(wc -c < $O/r/state.txt) bytes of text)"
cmp $O/r/mem.bin $O/n/mem.bin && echo "memories file: identical ($(wc -c < $O/r/mem.bin) bytes)"
for who in r n; do for from in r n; do
  d=$O/${who}_reads_$from; mkdir -p $d; cp $O/$from/state.txt $d/; rm -f $M
  if [ $who = r ]; then (cd $d && BUNDLE=$d $Q $B/dbench $R $B/p34.txt 79 o < $O/st_load.r.txt 2>/dev/null); else (cd $d && BUNDLE=$d $Q $B/dbench $N $B/$PN $NN o < $O/st_load.n.txt 2>/dev/null); fi
  [ -f $M ] && mv $M $d/mem_after.bin
done; done
for from in r n; do a=$O/r_reads_$from; b=$O/n_reads_$from; ok=1
  for f in $(cd $a && ls o.* mem_after.bin 2>/dev/null); do cmp -s $a/$f $b/$f || { ok=0; echo "  reading $from's: $f differs"; }; done
  [ $ok = 1 ] && echo "reading $from's state: both builds identical ($(ls $a | grep -c pbm) screens, messages, sound, outputs, memories file after)"; done
cmp -s $O/r_reads_r/o.hmi $O/r_reads_n/o.hmi && echo "the B34 reads either state the same"

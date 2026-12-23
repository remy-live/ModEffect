#!/bin/sh
# state.sh : what each build stores in the pedalboard, and each build reading the other's
B="$(cd "$(dirname "$0")" && pwd)"; Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/voice-screen.lv2/voice-screen.so
O=$B/out/state; rm -rf $O; mkdir -p $O; cd $O; F=/data/remy/voice-screen-slots.bin
python3 $B/tr.py $B/p21.txt < $B/st_save.txt > save.txt; python3 $B/tr.py $B/p21.txt < $B/st_load.txt > load.txt
for w in ref new; do L=$R; [ $w = new ] && L=$B/new.so; mkdir -p b1_$w; rm -f $F
  BUNDLE=$O/b1_$w SING=1 $Q $B/dbench $L $B/p21.txt 174 s_$w < save.txt; mv st.txt st_$w.txt; done
cmp st_ref.txt st_new.txt && echo "SAME STATE ($(wc -c < st_ref.txt) bytes of text, $(wc -l < st_ref.txt) properties)"
for w in ref new; do L=$R; [ $w = new ] && L=$B/new.so
  for from in ref new; do mkdir -p b2_${w}_$from; rm -f $F; cp st_$from.txt st_in.txt
    BUNDLE=$O/b2_${w}_$from SING=1 $Q $B/dbench $L $B/p21.txt 174 l_${w}_$from < load.txt; mv st2.txt st2_${w}_$from.txt; done; done
rm -f $F
for from in ref new; do cmp l_ref_$from.hmi l_new_$from.hmi && cmp st2_ref_$from.txt st2_new_$from.txt && echo "reading the state of $from: messages and state saved again identical"
  n=0; for p in l_ref_$from.*.pbm; do n=$((n+1)); cmp -s $p $(echo $p | sed s/l_ref/l_new/) || echo "  screen $p differs"; done; echo "  $n screens compared"; done

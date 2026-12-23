#!/bin/sh
# disk.sh : the favourites file. Each build saves three favourites, is started again and must find them:
#   a) with /data/remy available (the file goes there), b) the old file beside the bundle only, read from there.
# (on a machine without /data the file stays beside the bundle: checked once by hand, both builds wrote the same 1100 bytes)
B="$(cd "$(dirname "$0")" && pwd)"; Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/voice-screen.lv2/voice-screen.so
O=$B/out/disk; rm -rf $O; mkdir -p $O; cd $O
python3 $B/tr.py $B/p21.txt < $B/dk_save.txt > save.txt; python3 $B/tr.py $B/p21.txt < $B/dk_load.txt > load.txt
for w in ref new; do
  L=$R; [ $w = new ] && L=$B/new.so
  rm -f /data/remy/voice-screen-slots.bin; mkdir -p b_$w
  BUNDLE=$O/b_$w SING=1 $Q $B/dbench $L $B/p21.txt 174 s_$w < save.txt
  ls /data/remy > ls1_$w.txt 2>&1; ls b_$w >> ls1_$w.txt; cp /data/remy/voice-screen-slots.bin file_$w.bin
  BUNDLE=$O/b_$w SING=1 $Q $B/dbench $L $B/p21.txt 174 a_$w < load.txt
  # b) only the old file
  rm -f /data/remy/voice-screen-slots.bin; cp file_$w.bin b_$w/voice-slots.bin
  BUNDLE=$O/b_$w SING=1 $Q $B/dbench $L $B/p21.txt 174 b_$w < load.txt
  ls /data/remy > ls2_$w.txt 2>&1
done
for f in file; do cmp ${f}_ref.bin ${f}_new.bin && echo "$f identical ($(stat -c %s ${f}_ref.bin) bytes)"; done
for k in ls1 ls2; do cmp ${k}_ref.txt ${k}_new.txt && echo "$k same: $(tr '\n' ' ' < ${k}_ref.txt)"; done
for k in s a b; do n=0; bad=0; for p in ${k}_ref.*.pbm; do n=$((n+1)); cmp -s $p $(echo $p | sed s/_ref/_new/) || bad=$((bad+1)); done
  cmp -s ${k}_ref.hmi ${k}_new.hmi && m=same || m=DIFFERENT
  echo "run $k: messages $m, $n screens, $bad differing, sound $(python3 -c "import numpy as np; a=np.fromfile('${k}_ref.raw',dtype=np.float32); b=np.fromfile('${k}_new.raw',dtype=np.float32); print('max diff %.2e' % np.abs(a-b).max())")"; done

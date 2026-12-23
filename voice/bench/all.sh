#!/bin/sh
# all.sh : every script of the bench against the B21, on the bundle `make` built (stripped, as delivered).
#   mono: sound, screens at each snapshot, messages with their times (LEDs, labels, values, popups, MIDI, port requests), bands sent
#   then five scripts in stereo, the favourites file (disk.sh) and the pedalboard state (state.sh)
cd "$(dirname "$0")"; SO=$PWD/../work/voice-screen.lv2/voice-screen.so; cp new.so new.keep; cp $SO new.so
echo p21.txt > .pn
for s in 1 2 3 4 5 6 7 8 9 10 11 12; do python3 gen_fz.py $s; done
for f in a0 gal1 gal2 gal3 p1a p1b p2a p2b fv1 fv2 fv3 pn1 hm1 hm2 hm3 t1 t2 mc1 mc2 pg1 pg2 pg4 hw1 rnd1 rnd2 rnd3 rnd4 rnd5 rnd6 rnd7 rnd8 rndp1 rndp2 rndp3 rndp4 rndp5 rndp6 rndp7 rndp8 fz1 fz2 fz3 fz4 fz5 fz6 fz7 fz8 fz9 fz10 fz11 fz12; do
  HMITIME=1 W=400 ./one.sh $f.txt | grep -v '^$'; done
echo "== stereo"; echo p21s.txt > .pn
for f in rnd2 rndp3 fz2 p2b hm1; do PORTS=p21s.txt NP=176 IDX=1 HMITIME=1 W=400 ./one.sh $f.txt | grep -v '^$'; done
echo p21.txt > .pn
echo "== favourites file"; ./disk.sh 2>&1 | grep -v '^$'
echo "== state"; ./state.sh 2>&1
cp new.keep new.so

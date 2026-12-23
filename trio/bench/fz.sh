#!/bin/sh
# fz.sh seed... : random sessions against the B47
cd "$(dirname "$0")"; for s in "$@"; do python3 gen_fz.py $s; HMITIME=1 W=${W:-420} ./one.sh fz$s.txt | grep -v '^$'; done

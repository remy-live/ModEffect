#!/bin/sh
# fz.sh seed... : random sessions, screens + messages (with their times), then the bands sent
cd "$(dirname "$0")"; for s in "$@"; do python3 gen_fz.py $s; HMITIME=1 W=${W:-260} ./one.sh fz$s.txt; done

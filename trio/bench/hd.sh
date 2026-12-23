#!/bin/sh
# hd.sh name : first differences of the timed messages of a run already made
n=$1; diff out/$n/h_ref.txt out/$n/h_new.txt 2>/dev/null | head -${2:-24}

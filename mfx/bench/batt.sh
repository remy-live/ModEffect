#!/bin/sh
# batt.sh lib.so list out.log : every script of the list through fz.sh against one frozen build, two at a time
B="$(cd "$(dirname "$0")" && pwd)"; cd $B
( awk 'NR%2==1' $2 | while read f; do NEW=$1 W=330 ./fz.sh $f | grep -v '^$'; done > $3.a 2>&1 & )
awk 'NR%2==0' $2 | while read f; do NEW=$1 W=330 ./fz.sh $f | grep -v '^$'; done > $3.b 2>&1

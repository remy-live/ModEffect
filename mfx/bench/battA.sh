#!/bin/sh
# battA.sh libA.so list out.log : the acoustic edition, every script of the list through fzA.sh, one after the other
B="$(cd "$(dirname "$0")" && pwd)"; cd $B
while read f; do NEW=$1 W=330 ./fzA.sh $f | grep -v '^$'; done < $2 > $3 2>&1

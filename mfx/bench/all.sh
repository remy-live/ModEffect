#!/bin/sh
# all.sh : every script of the bench, new.so against the B77; one line each, then the count of perfect ones
cd "$(dirname "$0")"; ok=0; n=0
for f in gal*.txt t*.txt mc*.txt nav1.txt; do
  l=$(W=400 ./scr.sh $f); n=$((n+1))
  if echo "$l" | grep -q "differing 0: \[\]" && echo "$l" | grep -q "diff lines 0 \[\]"; then ok=$((ok+1)); else echo "$l" | cut -c1-260; fi
done; echo "screens and messages identical: $ok of $n scripts"

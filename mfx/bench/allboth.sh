#!/bin/sh
# every script, both editions, LED times included; one line for each that is not perfect
export LEDTIME=1
for ed in scr scrA; do ok=0; n=0
  for f in gal*.txt t_*.txt t1.txt mc*.txt nav1.txt p2?.txt pn?.txt wb?.txt web[124].txt hold?.txt led1.txt; do
    l=$(W=400 ./$ed.sh $f); n=$((n+1))
    if echo "$l" | grep -q "differing 0: \[\]" && echo "$l" | grep -q "diff lines 0 \[\]"; then ok=$((ok+1)); else echo "$ed $l" | cut -c1-300; fi
  done; echo "$ed: screens and messages identical in $ok of $n scripts"; done

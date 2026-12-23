#!/bin/sh
# worklist.sh : build, pair, and list what is not yet identical to the B21
cd "$(dirname "$0")" && ../bench/build.sh 2>&1 | grep " error"
python3 fpair.py ../bench/new.so /home/claude/dw/voice-screen.lv2/voice-screen.so > pair.txt 2>&1
tail -1 pair.txt
grep -v IDENTICAL pair.txt | grep -v "^identical" | sort -k5 -r | awk '{printf "%s(%s/%s %s) ",$1,$2,$4,$5}'; echo

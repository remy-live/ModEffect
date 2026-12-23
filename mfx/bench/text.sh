#!/bin/sh
# text.sh script... : the same scripts WITHOUT the drawn screen (their `show` lines taken out), new.so against the B77 -
# what the firmware's own text screen is sent when the full-screen page is not the one displayed
for f in "$@"; do n=$(basename $f .txt); grep -v '^show' $f > x_$n.txt; LEDTIME=1 TEXTTIME=1 ./scr.sh x_$n.txt | grep -v '^$'; rm -f x_$n.txt; done

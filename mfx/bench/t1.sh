#!/bin/sh
# t1.sh script : one script without its drawn screen, the two message logs side by side where they differ
grep -v '^show' $1 > x.txt; Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"
LEDTIME=1 TEXTTIME=1 $Q ./dbench /home/claude/dw/mfx-screen.lv2/mfx-screen.so p77.txt 223 o_ref < x.txt; LEDTIME=1 TEXTTIME=1 $Q ./dbench ./new.so p77.txt 223 o_new < x.txt
diff -U${U:-2} o_ref.hmi o_new.hmi; rm -f x.txt

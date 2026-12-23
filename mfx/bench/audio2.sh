#!/bin/sh
# audio2.sh : the sound with settings moved (types, voices, gates, levels, menus), against the B77
Q="qemu-aarch64 -L /usr/aarch64-linux-gnu"; R=/home/claude/dw/mfx-screen.lv2/mfx-screen.so
t(){ printf "$2" > /tmp/a2.txt; $Q ./dbench $R p77.txt 223 o_ref < /tmp/a2.txt; $Q ./dbench ./new.so p77.txt 223 o_new < /tmp/a2.txt; printf "%-14s " "$1"; python3 cmp.py 2>/dev/null | sed -n 1p; }
t lamp      "set 13 1\nset 10 0.8\nrun 0.5\nset 4 1\nrun 3\n"
t drive_gate "set 100 -40\nset 12 3\nset 11 3000\nrun 0.5\nset 4 1\nrun 3\n"
t fuzz_set  "set 14 0.9\nset 15 6000\nset 16 -4\nset 101 -45\nrun 0.5\nset 5 1\nrun 3\n"
for v in 1 2 3 4 5; do t "amp_voice$v" "set 63 $v\nset 57 0.7\nrun 0.5\nset 56 1\nrun 3\n"; done
t amp_knobs "set 58 0.8\nset 60 0.2\nset 61 0.9\nset 62 0.7\nset 65 0.4\nset 66 0.9\nset 64 2\nset 102 -50\nrun 0.5\nset 56 1\nrun 3\n"
for v in 1 2 3; do t "oct_voice$v" "set 114 $v\nset 115 0.6\nset 116 3\nrun 0.5\nset 49 1\nrun 3\n"; done
t oct_set   "set 50 0.9\nset 51 800\nset 52 300\nrun 0.5\nset 49 1\nrun 3\n"
t chorus_set "set 17 1.5\nset 18 0.9\nset 19 0.8\nset 119 4\nrun 0.5\nset 6 1\nrun 3\n"
t delay_set "set 20 250\nset 21 0.7\nset 22 0.6\nset 38 2\nset 39 2000\nset 46 0.5\nset 120 -3\nset 23 2\nrun 0.5\nset 7 1\nrun 3\nset 7 0\nrun 2\n"
t trem_set  "set 32 0.9\nset 33 0.9\nset 34 4\nset 121 2\nrun 0.5\nset 31 1\nrun 3\n"
t solo_set  "set 28 9\nset 29 0.9\nset 30 6\nrun 0.5\nset 27 1\nrun 3\n"
t reverb_set "set 74 0.9\nset 75 0.8\nset 76 0.6\nset 77 4\nset 78 0.2\nset 79 0.5\nset 81 3\nrun 0.5\nset 73 1\nrun 3\nset 73 0\nrun 2\n"
t all_on    "run 0.5\nset 4 1\nset 5 1\nset 6 1\nset 7 1\nset 27 1\nset 31 1\nset 49 1\nset 56 1\nset 73 1\nrun 4\n"
t gate      "set 24 -40\nrun 3\n"
t xfade     "set 8 50\nrun 0.5\nset 5 1\nrun 0.5\nset 5 0\nrun 0.5\nset 6 1\nrun 0.5\nset 6 0\nrun 1\n"
t menus     "run 0.3\nset 40 2\nset 41 3\nset 42 2\nset 43 3\nset 44 2\nset 45 2\nset 53 2\nset 80 3\nrun 0.5\nset 4 1\nset 5 1\nset 6 1\nset 7 1\nset 27 1\nset 31 1\nset 49 1\nset 73 1\nrun 3\n"
t chain     "set 82 0\nset 88 0\nrun 0.5\nset 4 1\nset 49 1\nset 5 1\nrun 2\nset 91 1\nrun 0.1\nset 91 0\nrun 2\n"

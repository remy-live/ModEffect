#!/bin/sh
# fzA.sh script... : the acoustic edition - newA.so against the installed MFX Acoustic B32, compared as fz.sh does
B="$(cd "$(dirname "$0")" && pwd)"
REF=/home/claude/dw/mfx-acoustic-screen.lv2/mfx-acoustic-screen.so PORTS=pA32n.txt NEW=${NEW:-$B/newA.so} $B/fz.sh "$@"

#!/bin/sh
# Refuse libm and any symbol beyond GLIBC_2.17 (Dwarf baseline)
SO="$1"; [ -z "$SO" ] && SO=stage-whammy.lv2/whammy.so
R=aarch64-linux-gnu-readelf
if $R -d "$SO" | grep NEEDED | grep -qv 'libc.so.6\|ld-linux'; then
  echo "FAIL: dependency beyond libc"; $R -d "$SO" | grep NEEDED; exit 1
fi
MAX=$($R --dyn-syms "$SO" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
case "$MAX" in GLIBC_2.17|GLIBC_2.1[0-6]|GLIBC_2.[0-9]) ;; *) echo "FAIL: $MAX > GLIBC_2.17"; exit 1;; esac
echo "ABI OK ($MAX, libc only)"

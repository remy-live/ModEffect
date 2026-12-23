#!/bin/sh
# Refuse libm et tout symbole GLIBC au-dela de 2.17 ; exige lv2_descriptor exporte.
so="$1"; rc=0
if aarch64-linux-gnu-readelf -d "$so" | grep -q 'libm\.so'; then echo "ABI: depend de libm"; rc=1; fi
bad=$(aarch64-linux-gnu-readelf -sW "$so" | grep -oE 'GLIBC_2\.[0-9]+' | sort -u | awk -F. '$2>17')
if [ -n "$bad" ]; then echo "ABI: symboles trop recents : $bad"; rc=1; fi
aarch64-linux-gnu-readelf -sW "$so" | grep -q ' lv2_descriptor$' || { echo "ABI: lv2_descriptor absent"; rc=1; }
[ $rc -eq 0 ] && echo "ABI OK ($so) : $(aarch64-linux-gnu-readelf -sW "$so" | grep -oE 'GLIBC_2\.[0-9]+' | sort -u | tr '\n' ' ')"
exit $rc

#!/bin/sh
# check_abi.sh -- refuse any binary the Dwarf's glibc cannot resolve.
# Usage: ./check_abi.sh eq10s.lv2/eq10s.so
set -e
SO="$1"
[ -f "$SO" ] || { echo "usage: $0 <plugin.so>"; exit 2; }
RE=${READELF:-aarch64-linux-gnu-readelf}
fail=0

echo "== $SO"
echo "-- build tag: $(grep -ao 'BUILD_TAG=[A-Z0-9_]*' "$SO" | head -1)"

echo "-- shared libraries:"
$RE -d "$SO" | grep NEEDED || true
if $RE -d "$SO" | grep -q 'libm\.so'; then
    echo "   FAIL: links against libm"; fail=1
else
    echo "   ok: no libm"
fi

echo "-- glibc symbol versions (baseline GLIBC_2.17):"
BAD=$($RE -sW --dyn-syms "$SO" \
      | grep UND \
      | grep -o 'GLIBC_2\.[0-9]*' \
      | sort -u \
      | awk -F. '$3 > 17 {print}')
if [ -n "$BAD" ]; then
    echo "   FAIL: requires $BAD"
    $RE -sW --dyn-syms "$SO" | grep UND | grep -E 'GLIBC_2\.(1[89]|[2-9][0-9])'
    fail=1
else
    echo "   ok: nothing newer than GLIBC_2.17"
fi

echo "-- exported symbol:"
if $RE -sW --dyn-syms "$SO" | grep -q ' lv2_descriptor$'; then
    echo "   ok: lv2_descriptor is exported"
else
    echo "   FAIL: lv2_descriptor is not exported (visibility?)"; fail=1
fi

[ $fail -eq 0 ] && echo "ABI OK" || echo "ABI KO"
exit $fail

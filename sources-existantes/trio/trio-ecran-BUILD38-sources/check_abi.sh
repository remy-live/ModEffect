#!/bin/sh
so="$1"; bad=0
readelf -d "$so" | grep -q "libm\.so" && { echo "  ECHEC: depend de libm"; bad=1; }
for v in $(readelf -V "$so" 2>/dev/null | grep -o 'GLIBC_2\.[0-9]*' | sort -u); do
  n=$(echo "$v" | cut -d. -f2); [ "$n" -gt 17 ] && { echo "  ECHEC: $v"; bad=1; }
done
cls=$(od -An -tx1 -N1 -j4 "$so" | tr -d ' ')
[ "$cls" = "02" ] || { echo "  ECHEC: ELF class $cls, attendu 02 (64 bits)"; bad=1; }
echo "  glibc : $(readelf -V "$so" | grep -o 'GLIBC_2\.[0-9]*' | sort -u | tr '\n' ' ')"
echo "  libs  : $(readelf -d "$so" | grep NEEDED | sed 's/.*\[\(.*\)\]/\1/' | tr '\n' ' ')"
echo "  ELF   : class $cls (64 bits)"
echo "  marque: $(grep -ao 'BUILD_TAG=TRIO[A-Z]*_BUILD[0-9]*_AARCH64_[0-9]*' "$so" | head -1)"
[ "$bad" = 0 ] && echo "  ABI OK"
exit $bad

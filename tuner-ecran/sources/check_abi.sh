#!/bin/sh
# Fails if the binary asks the Dwarf for anything its glibc may not have.
# The aarch64 baseline is GLIBC_2.17; anything newer fails to instantiate
# with "Error adding effect" even though the file is present and correct.
SO="${1:-dwarf-tuner-screen.lv2/dwarf-tuner-screen.so}"
NM="${NM:-aarch64-linux-gnu-nm}"
READELF="${READELF:-aarch64-linux-gnu-readelf}"
rc=0

echo "== shared libraries needed =="
$READELF -d "$SO" | grep NEEDED
if $READELF -d "$SO" | grep -q "libm.so"; then
    echo "FAIL: depends on libm; keep the maths self contained"
    rc=1
fi

echo "== glibc symbol versions =="
bad=$($NM -D --undefined-only "$SO" | grep -o 'GLIBC_[0-9.]*' | sort -u \
      | grep -v '^GLIBC_2\.17$')
$NM -D --undefined-only "$SO" | grep -o 'GLIBC_[0-9.]*' | sort -u
if [ -n "$bad" ]; then
    echo "FAIL: needs symbol versions newer than GLIBC_2.17:"
    echo "$bad"
    $NM -D --undefined-only "$SO" | grep -v 'GLIBC_2\.17'
    rc=1
fi

echo "== exported entry point =="
if $NM -D "$SO" | grep -q " T lv2_descriptor"; then
    echo "lv2_descriptor exported"
else
    echo "FAIL: lv2_descriptor is not exported"
    rc=1
fi

[ $rc -eq 0 ] && echo "ABI ok"
exit $rc

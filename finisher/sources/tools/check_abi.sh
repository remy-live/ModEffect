#!/bin/sh
# check_abi.sh lib.so TAG_PREFIX : what the Dwarf will accept — aarch64, libc only
# (no libm), nothing newer than GLIBC 2.17 — and the build tag is in the binary.
set -e
so="$1"; tag="$2"; od=aarch64-linux-gnu-objdump
$od -f "$so" | grep -q "aarch64" || { echo "$so: not aarch64"; exit 1; }
needed=$($od -p "$so" | awk '/NEEDED/{print $2}' | tr '\n' ' ')
for n in $needed; do case "$n" in libc.so.6|ld-linux-aarch64.so.1) ;; *) echo "$so: needs $n (libc only)"; exit 1;; esac; done
worst=$($od -T "$so" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
[ "$(printf '%s\nGLIBC_2.17\n' "$worst" | sort -V | tail -1)" = "GLIBC_2.17" ] || { echo "$so: needs $worst (2.17 at most)"; exit 1; }
found=$(grep -ao "BUILD_TAG=${tag}[0-9]*_AARCH64_[0-9]*" "$so" | head -1)
[ -n "$found" ] || { echo "$so: no BUILD_TAG=${tag}..."; exit 1; }
echo "$so: aarch64, $needed, at most $worst, $found"

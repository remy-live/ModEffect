#!/bin/sh
# build.sh : Finisher from ../work with symbols (new.so)
cd "$(dirname "$0")/../work/src" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fno-math-errno -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -I. $EXTRA -DBUILD_TAG='"FINISHER_BUILD15_AARCH64_20261223"' \
  -Wl,--no-undefined -Wl,-O1 -o ../../bench/new.so finisher.c

#!/bin/sh
# build.sh : Voice Screen from ../work with symbols (new.so)
cd "$(dirname "$0")/../work/src" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -fno-math-errno -Wall -Wextra -Wno-unused-parameter $EXTRA \
  -Wl,--no-undefined -Wl,-O1 -o ../../bench/new.so voice.c

#!/bin/sh
# build.sh : Stage Whammy from ../work with symbols (new.so)
cd "$(dirname "$0")/../work" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fno-math-errno -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -Isrc $EXTRA -Wl,--no-undefined -Wl,-O1 -o ../bench/new.so src/whammy.c

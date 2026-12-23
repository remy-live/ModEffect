#!/bin/sh
# build.sh : TRIO ECRAN from ../work with symbols (new.so)
cd "$(dirname "$0")/../work" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -fno-math-errno -Wall -Wextra -Wno-unused-parameter -I. -Iinclude $EXTRA -Wl,--no-undefined -Wl,-O1 -o ../bench/new.so trio.c

#!/bin/sh
# build.sh : TUNER ECRAN from ../work with symbols (new.so), the flags of its Makefile
cd "$(dirname "$0")/../work" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fno-math-errno -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -I. $EXTRA -Wl,--no-undefined -Wl,-O1 -o ../bench/new.so dwarf-tuner.c tuner_core.c tuner_screen.c

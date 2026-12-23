#!/bin/sh
# buildA.sh : the acoustic screen edition from ../work, with symbols (newA.so)
cd "$(dirname "$0")/../work" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-stringop-truncation -Isrc -DMFX_ACOUSTIC \
  \
  -Wl,--no-undefined -Wl,-O1 -o ../bench/newA.so src/mfx.c src/tuner_core.c src/tuner_screen.c

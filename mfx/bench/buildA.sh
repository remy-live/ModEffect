#!/bin/sh
# buildA.sh : the acoustic screen edition from ../work, with symbols (newA.so)
cd "$(dirname "$0")/../work" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Isrc -DMFX_ACOUSTIC \
  -DMFX_URI='"http://remy-live.github.io/lv2/mfx-acoustic-screen"' -DMFX_HELLO='"MFXA SCR"' \
  -Wl,--no-undefined -Wl,-O1 -o ../bench/newA.so src/mfx.c src/tuner_core.c src/tuner_screen.c

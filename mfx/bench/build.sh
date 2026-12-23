#!/bin/sh
# build.sh : the screen edition of MFX from ../work, with symbols (new.so) for the bench and fmatch
cd "$(dirname "$0")/../work" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Isrc -DMFX_SCREEN_ED \
  -DMFX_URI='"http://remy-live.github.io/lv2/mfx-screen"' -DMFX_HELLO='"MFX SCR"' \
  -Wl,--no-undefined -Wl,-O1 -o ../bench/new.so src/mfx.c src/tuner_core.c src/tuner_screen.c

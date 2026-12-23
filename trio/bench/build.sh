#!/bin/sh
# build.sh : TRIO ECRAN from ../work with symbols (new.so), saying the three words build 47 says in French
# (-DTRIO_WORDS_B47), so that everything can be compared to it
cd "$(dirname "$0")/../work" && aarch64-linux-gnu-gcc -std=c99 -O3 -ffp-contract=fast -fPIC -shared -DNDEBUG -fvisibility=hidden \
  -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-stringop-truncation -Isrc -DTRIO_WORDS_B47 $EXTRA \
  -Wl,--no-undefined -Wl,-O1 -o ../bench/new.so src/trio.c

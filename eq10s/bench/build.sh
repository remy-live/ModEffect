#!/bin/sh
# build.sh : EQ10S from ../work with symbols (new.so), the flags of its Makefile
cd "$(dirname "$0")/../work/eq10s.lv2" && aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -fPIC -fvisibility=hidden -ffast-math -fno-math-errno \
  -shared $EXTRA -Wl,--no-undefined -Wl,-z,defs -o ../../bench/new.so plugin.c

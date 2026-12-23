#!/bin/sh
# scr.sh script... : each script through one.sh (one after the other: the two builds of a script already run side by side)
for f in "$@"; do "$(dirname "$0")/one.sh" $f; done

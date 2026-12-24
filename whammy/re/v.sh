#!/bin/sh
# v.sh file from to [cols] : a stretch of a show.py listing, packed in columns
sed -n "$2,$3p" "$1" | sed 's/<[^>]*>//; s/  */ /g; s/00000000000000000e+00//' | cut -c1-44 | pr -${4:-4} -t -w 184

#!/bin/sh
# rd.sh f a b : a region of a function of the B47, compact (two instructions a line)
python3 show.py $1 $2 $3 | grep -v '^ *[0-9]* \(stp\|ldp\|nop\)' | sed 's/ <[^>]*>//' | cut -c1-72 | paste - - | sed 's/\t/  | /' | cut -c1-150

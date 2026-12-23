#!/usr/bin/env python3
"""strs.py [f_addr] : every string a function of the B47 refers to, with the instruction index"""
import sys, subprocess, re
fs = sys.argv[1:] or ['f_19ac0']
for f in fs:
    o = subprocess.run(['python3', 'show.py', f], capture_output=True, text=True).stdout
    for l in o.split('\n'):
        m = re.match(r'\s*(\d+) .*; "(.*)"$', l)
        if m: print(f, m.group(1), m.group(2))

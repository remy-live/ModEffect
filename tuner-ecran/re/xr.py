#!/usr/bin/env python3
"""xr.py f_addr index... : the instructions of the function that branch to these indices"""
import sys, subprocess, re
o = subprocess.run(['python3', 'show.py', sys.argv[1]], capture_output=True, text=True).stdout.split('\n')
for t in sys.argv[2:]:
    print(t, '<-', ' '.join(l.split()[0] for l in o if re.search(r'@%s\b' % t, l)))

#!/usr/bin/env python3
"""tl.py dir [ref|new] : the texts of the two feet over time, one line per change (labels and values of hit_l 1003 / hit_r 1004), and the popups"""
import sys, re
d = sys.argv[1]; w = sys.argv[2] if len(sys.argv) > 2 else 'ref'
cur = {}; last = None; t0 = None
for l in open('out/%s/o_%s.hmi' % (d, w)):
    m = re.match(r'(label|value|popup|led) (\d+) (.*) @([0-9.]+)', l)
    if not m: continue
    k, a, txt, t = m.groups()
    if a not in ('1003', '1004'): continue
    if t != t0 and t0 is not None:
        s = 'L[%s|%s|%s] R[%s|%s|%s]' % (cur.get(('label','1003'),''), cur.get(('value','1003'),''), cur.get(('led','1003'),'').split()[0] if cur.get(('led','1003')) else '', cur.get(('label','1004'),''), cur.get(('value','1004'),''), cur.get(('led','1004'),'').split()[0] if cur.get(('led','1004')) else '')
        if s != last: print(t0, s); last = s
    cur[(k, a)] = txt; t0 = t

#!/usr/bin/env python3
"""pd.py snap [id] : rows where new and ref differ ('+' only in new, '-' only in ref, '#' both)"""
import sys
n = sys.argv[1]; i = sys.argv[2] if len(sys.argv) > 2 else '1'
A = open('o_new.%s.%s.pbm' % (n, i)).read().split('\n')[2:66]; B = open('o_ref.%s.%s.pbm' % (n, i)).read().split('\n')[2:66]
for y, (a, b) in enumerate(zip(A, B)):
    if a != b: print('%2d %s' % (y, ''.join('#' if p == '1' and q == '1' else '+' if p == '1' else '-' if q == '1' else '.' for p, q in zip(a, b))))

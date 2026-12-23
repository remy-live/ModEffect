#!/usr/bin/env python3
"""pd.py dir snap [id] : rows where new and ref differ ('+' only in new, '-' only in ref, '#' both)"""
import sys
d, n = sys.argv[1], sys.argv[2]; i = sys.argv[3] if len(sys.argv) > 3 else '1'
A = open('out/%s/o_new.%s.%s.pbm' % (d, n, i)).read().split('\n')[2:66]; B = open('out/%s/o_ref.%s.%s.pbm' % (d, n, i)).read().split('\n')[2:66]
print('   ' + ''.join(str((x // 10) % 10) for x in range(128)))
for y, (a, b) in enumerate(zip(A, B)):
    if a != b: print('%2d %s' % (y, ''.join('#' if p == '1' and q == '1' else '+' if p == '1' else '-' if q == '1' else '.' for p, q in zip(a, b))))

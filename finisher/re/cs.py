#!/usr/bin/env python3
"""cs.py f_addr [from to] : each call of a function with what was last put in its argument registers"""
import sys, subprocess, re
f = sys.argv[1]; a = int(sys.argv[2]) if len(sys.argv) > 2 else 0; b = int(sys.argv[3]) if len(sys.argv) > 3 else 10**9
o = subprocess.run(['python3', 'show.py', f], capture_output=True, text=True).stdout.split('\n')
ins = []
for l in o:
    m = re.match(r'\s*(\d+) (\S+)\s*(.*)', l)
    if m: ins.append((int(m.group(1)), m.group(2), re.sub(r' <[^>]*>', '', m.group(3))))
for k, (i, mn, op) in enumerate(ins):
    if mn not in ('bl', 'blr') or not (a <= i <= b): continue
    args = {}
    for j in range(k - 1, max(k - 40, -1), -1):
        i2, mn2, op2 = ins[j]
        if mn2 in ('bl', 'blr', 'b', 'ret') or mn2.startswith('b.') or mn2 in ('cbz', 'cbnz', 'tbz', 'tbnz'):
            if mn2 in ('bl', 'blr'): break
            continue
        m = re.match(r'([wxsd])(\d+), (.*)', op2)
        if m and int(m.group(2)) < 8 and mn2 not in ('str', 'strb', 'strh', 'stur', 'cmp', 'fcmpe', 'fcmp', 'tst', 'stp', 'ccmp'):
            r = ('f' if m.group(1) in 'sd' else 'r') + m.group(2)
            if r not in args:
                v = m.group(3)
                s = re.search(r'; "(.*)"$', v)
                args[r] = '"%s"' % s.group(1) if s else (mn2 + ' ' + v if mn2 not in ('mov', 'fmov') else v)
    print('%5d %s %-7s %s' % (i, mn, op, '  '.join('%s=%s' % (r, args[r][:26]) for r in sorted(args))))

#!/usr/bin/env python3
"""trmap.py dir... : texts that differ between new and ref at the same place (same kind, same address, same time), most frequent first"""
import sys, collections, re
m = collections.Counter()
for d in sys.argv[1:]:
    A = collections.defaultdict(list); B = collections.defaultdict(list)
    for src, dst in (('o_new.hmi', A), ('o_ref.hmi', B)):
        for l in open('out/%s/%s' % (d, src)):
            w = l.rstrip('\n').split(' @'); k = w[0].split(' ', 2)
            if k[0] in ('label', 'value', 'unit', 'popup') and len(w) > 1: dst[(k[0], k[1], w[1])].append(k[2] if len(k) > 2 else '')
    for k in A:
        if k in B and len(A[k]) == len(B[k]):
            for a, b in zip(A[k], B[k]):
                if a != b: m[(a, b)] += 1
for (a, b), n in m.most_common(int(__import__('os').environ.get('N', '80'))): print('%d  %r -> %r' % (n, a, b))

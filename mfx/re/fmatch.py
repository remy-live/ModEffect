#!/usr/bin/env python3
"""Which functions of a build with symbols are found, unchanged, in a stripped binary?
   fmatch.py sym.so stripped.so   ->  per function: found at / not found
Instructions are compared word for word, with what moves when code moves masked out:
bl/b to another function, adrp, and the add/ldr/str low-12 that follows an adrp."""
import subprocess, struct, sys
def text(path):
    out = subprocess.run(['aarch64-linux-gnu-readelf', '-S', '-W', path], capture_output=True, text=True).stdout
    for l in out.split('\n'):
        p = l.replace('[', ' ').replace(']', ' ').split()
        if len(p) > 5 and p[1] == '.text': addr, off, size = int(p[3], 16), int(p[4], 16), int(p[5], 16)
    d = open(path, 'rb').read()[off:off + size]
    return addr, list(struct.unpack('<%dI' % (size // 4), d))
def norm(words, base, lo, hi):
    """mask what depends on where the code and the data sit; lo..hi = the function's own range"""
    out = []; adrp = set()
    for k, w in enumerate(words):
        pc = base + 4 * k
        if (w & 0x7C000000) == 0x14000000:                    # b / bl
            imm = w & 0x3FFFFFF; imm -= (imm & 0x2000000) << 1
            if not (lo <= pc + 4 * imm < hi): w &= 0xFC000000
        elif (w & 0x9F000000) == 0x90000000:                  # adrp
            adrp.add(w & 31); w &= 0x9F00001F
        elif (w & 0x7F800000) == 0x11000000 and ((w >> 5) & 31) in adrp:   # add xN, xN, #lo12
            w &= 0xFFC003FF
        elif (w & 0x3B000000) == 0x39000000 and ((w >> 5) & 31) in adrp:   # ldr/str [xN, #lo12]
            w &= 0xFFC003FF
        out.append(w)
    return out
if __name__ == '__main__':
    sa, sw = text(sys.argv[1]); ta, tw = text(sys.argv[2])
    nm = subprocess.run(['aarch64-linux-gnu-nm', '-S', sys.argv[1]], capture_output=True, text=True).stdout
    funcs = sorted((int(p[0], 16), int(p[1], 16), p[3]) for p in (l.split() for l in nm.split('\n')) if len(p) == 4 and p[2] in 'tT')
    tn = norm(tw, ta, 0, 0)        # the stripped side: every branch masked as external first
    # index of the stripped text by first 3 normalised words is not reliable for inner branches: compare with per-candidate normalisation
    import collections
    first = collections.defaultdict(list)
    for i, w in enumerate(tw): first[w].append(i)
    found = 0; missing = []
    for a, s, name in funcs:
        k0 = (a - sa) // 4; n = s // 4; ref = norm(sw[k0:k0 + n], a, a, a + s)
        hit = None
        cands = range(len(tw) - n + 1)
        for i in cands:
            if (tw[i] & 0xFFC00000) != (sw[k0] & 0xFFC00000) and tw[i] != sw[k0]: continue
            c = norm(tw[i:i + n], ta + 4 * i, ta + 4 * i, ta + 4 * (i + n))
            if c == ref: hit = ta + 4 * i; break
        if hit is None: missing.append((s, name))
        else: found += 1; print('%-32s %6d  = %x' % (name, s, hit))
    print('--- %d of %d found; changed or gone:' % (found, len(funcs)))
    for s, name in sorted(missing, reverse=True): print('%-32s %6d' % (name, s))

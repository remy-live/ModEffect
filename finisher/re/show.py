#!/usr/bin/env python3
"""show.py f_addr [from to] : a function of the reference, float immediates decoded"""
import sys, pickle, struct, re
ref = pickle.load(open('/home/claude/dw/finisher.lv2/finisher.so.funcs.pkl', 'rb'))
f = ref[sys.argv[1]]; a = int(sys.argv[2]) if len(sys.argv) > 2 else 0; b = int(sys.argv[3]) if len(sys.argv) > 3 else len(f)
base = f[0][0]; pend = {}
BIN = open('/home/claude/dw/finisher.lv2/finisher.so', 'rb').read(); page = {}
def cstr(v):
    if not (0x19d70 <= v < 0x1ab00): return None       # the read-only data of the B14 (its file offset is its address)
    e = BIN.index(b'\0', v); t = BIN[v:e]
    return t.decode('latin1') if 1 <= len(t) <= 40 and all(32 <= c < 127 for c in t) else None
for k, (ad, mn, op) in enumerate(f):
    note = ''
    m = re.match(r'(w\d+), #(0x[0-9a-f]+)$', op)
    if mn == 'mov' and m: pend[m.group(1)] = int(m.group(2), 16)
    m = re.match(r'(w\d+), #(0x[0-9a-f]+), lsl #16', op)
    if mn == 'movk' and m:
        v = (pend.get(m.group(1), 0) & 0xFFFF) | (int(m.group(2), 16) << 16); pend[m.group(1)] = v
        note = '   ; %.7g' % struct.unpack('<f', struct.pack('<I', v))[0]
    m = re.match(r'(x\d+), ([0-9a-f]+) ', op)
    if mn == 'adrp' and m: page[m.group(1)] = int(m.group(2), 16)
    m = re.match(r'(x\d+), (x\d+), #(0x[0-9a-f]+)$', op)
    if mn == 'add' and m and m.group(2) in page:
        t = cstr(page[m.group(2)] + int(m.group(3), 16))
        if t: note = '   ; "%s"' % t
    if mn in ('b', 'bl', 'cbz', 'cbnz', 'tbz', 'tbnz') or mn.startswith('b.'):
        t = op.split(',')[-1].split()[0]
        try:
            r = int(t, 16) - base
            op = op.replace(t, ('@%d' % (r // 4)) if 0 <= r < 4 * len(f) else 'f_' + t)
        except ValueError: pass
        op = re.sub(r'<.*?>', '', op)
    if a <= k < b: print('%4d %-6s %s%s' % (k, mn, op, note))

#!/usr/bin/env python3
"""Shared: disassemble a .so into functions.
   With symbols: from nm. Stripped: starts = bl targets + relative relocations into .text."""
import subprocess, re, collections
def sh(*a): return subprocess.run(a, capture_output=True, text=True).stdout
def text_range(path):
    for l in sh('aarch64-linux-gnu-readelf', '-S', '-W', path).split('\n'):
        p = l.replace('[', ' ').replace(']', ' ').split()
        if len(p) > 5 and p[1] == '.text': return int(p[3], 16), int(p[3], 16) + int(p[5], 16)
def disasm(path):
    """[(addr, mnemonic, operands)]"""
    out = []
    for l in sh('aarch64-linux-gnu-objdump', '-d', '--no-show-raw-insn', '-j', '.text', path).split('\n'):
        m = re.match(r'\s+([0-9a-f]+):\s+(\S+)\s*(.*)', l)
        if m: out.append((int(m.group(1), 16), m.group(2), m.group(3).split('//')[0].strip()))
    return out
def starts_stripped(path, ins):
    lo, hi = text_range(path); s = set()
    for a, mn, op in ins:
        if mn == 'bl':
            t = int(op.split()[0], 16)
            if lo <= t < hi: s.add(t)
    for l in sh('aarch64-linux-gnu-readelf', '-r', '-W', path).split('\n'):
        p = l.split()
        if len(p) >= 4 and 'RELATIVE' in p[2]:
            t = int(p[3], 16)
            if lo <= t < hi and t % 4 == 0: s.add(t)
    for l in sh('aarch64-linux-gnu-nm', '-D', '--defined-only', path).split('\n'):
        p = l.split()
        if len(p) == 3 and p[1] in 'Tt': s.add(int(p[0], 16))
    return sorted(s)
def functions(path, symbols):
    ins = disasm(path); lo, hi = text_range(path)
    if symbols:
        names = {}
        for l in sh('aarch64-linux-gnu-nm', path).split('\n'):
            p = l.split()
            if len(p) == 3 and p[1] in 'tT': names[int(p[0], 16)] = p[2]
        st = sorted(names)
    else:
        st = starts_stripped(path, ins); names = {a: 'f_%x' % a for a in st}
    idx = {a: i for i, (a, _, _) in enumerate(ins)}
    fs = collections.OrderedDict()
    for k, a in enumerate(st):
        if a not in idx: continue
        end = st[k + 1] if k + 1 < len(st) else hi
        fs[names[a]] = [x for x in ins[idx[a]:] if x[0] < end]
    return fs
def canon(fn):
    """operands with what moves masked: branch targets relative, adrp pages, stack-independent"""
    base = fn[0][0]; out = []; pages = set()
    for a, mn, op in fn:
        if mn == 'nop': continue                              # alignment only
        regs = re.findall(r'\bx\d+', op)
        if mn == 'adrp': pages.add(regs[0])
        elif mn == 'add' and len(regs) >= 2 and regs[1] in pages and '#' in op:
            op = re.sub(r'#0x[0-9a-f]+|#\d+', '#LO', op)       # where the data sits
            if regs[0] != regs[1]: pages.discard(regs[0])
        elif mn in ('ldr', 'ldrsw', 'ldrb', 'ldrh', 'str', 'ldp') and '[' in op:
            m = re.search(r'\[(x\d+), #(\d+)\]', op)
            if m and m.group(1) in pages: op = op.replace('#' + m.group(2), '#LO')
            dst = regs[0] if regs else None
            if dst in pages and mn != 'str' and not (m and m.group(1) == dst and False): pages.discard(dst)
        elif regs and regs[0] in pages and mn not in ('cmp', 'str', 'stp', 'cbz', 'cbnz', 'tst'):
            pages.discard(regs[0])
        if mn in ('b', 'bl') or mn.startswith('b.') or mn in ('cbz', 'cbnz', 'tbz', 'tbnz'):
            parts = op.split(',')
            t = parts[-1].strip().split()[0]
            try:
                tv = int(t, 16)
                rel = tv - base
                parts[-1] = (' +%x' % rel) if 0 <= rel < 4 * len(fn) else ' EXT'
            except ValueError: pass
            op = ','.join(parts)
        elif mn == 'adrp': op = op.split(',')[0] + ', PAGE'
        out.append(mn + ' ' + op)
    return out

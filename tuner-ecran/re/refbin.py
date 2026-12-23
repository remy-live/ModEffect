"""refbin.py : the reference binary these tools read - its path is the one line of ref.txt, beside this file.
REF (path), FUNCS (its functions, disassembled once and kept in <path>.funcs.pkl), BIN (its bytes),
RODATA (address range of its read-only data; in these binaries a file offset is its address there),
REL (its relative relocations: where -> what address)."""
import os, pickle, subprocess, re
HERE = os.path.dirname(os.path.abspath(__file__))
REF = open(os.path.join(HERE, 'ref.txt')).read().strip()
BIN = open(REF, 'rb').read()
def _funcs():
    p = REF + '.funcs.pkl'
    if not os.path.exists(p):
        from funcs import functions
        pickle.dump(functions(REF, False), open(p, 'wb'))
    return pickle.load(open(p, 'rb'))
FUNCS = _funcs()
def _rodata():
    for l in subprocess.run(['aarch64-linux-gnu-readelf', '-SW', REF], capture_output=True, text=True).stdout.split('\n'):
        p = l.replace('[', ' ').replace(']', ' ').split()
        if len(p) > 5 and p[1] == '.rodata': return int(p[3], 16), int(p[3], 16) + int(p[5], 16)
    return 0, 0
RODATA = _rodata()
def _rel():
    out = subprocess.run(['aarch64-linux-gnu-readelf', '-rW', REF], capture_output=True, text=True).stdout
    return {int(m.group(1), 16): int(m.group(2), 16) for m in re.finditer(r'^([0-9a-f]{16})\s+\S+\s+R_AARCH64_RELATIVE\s+([0-9a-f]+)', out, re.M)}
REL = _rel()
def cstr(v, most=40):
    if not (RODATA[0] <= v < RODATA[1]): return None
    e = BIN.index(b'\0', v); t = BIN[v:e]
    return t.decode('latin1') if 1 <= len(t) <= most and all(32 <= c < 127 for c in t) else None

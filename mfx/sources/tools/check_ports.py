#!/usr/bin/env python3
"""check_ports.py bundle.ttl [other.ttl...] : the descriptors against src/mfx.c, and against each other.

  - every descriptor: indexes 0..n-1 without a gap, symbols and names unique, default within minimum..maximum
  - the port enum of src/mfx.c: as many ports as the descriptor, and each index written in a comment
    of the enum ("/* 135 ... */") is the value the compiler gives that line
  - several descriptors (the two editions): same symbols, same kinds, in the same order

Ports are only ever added at the end; this is what notices a slip."""
import re, sys, os
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = []

def ports_of(path):
    text = open(path).read(); out = []
    for block in re.split(r'\]\s*[,;.]\s*\[?', text):
        m = re.search(r'lv2:index\s+(\d+)\s*;\s*lv2:symbol\s+"([^"]+)"\s*;\s*lv2:name\s+"([^"]*)"', block)
        if not m: continue
        kind = ('audio' if 'lv2:AudioPort' in block else 'cv' if 'lv2:CVPort' in block else 'atom' if 'atom:AtomPort' in block else 'control') + \
               ('-in' if 'lv2:InputPort' in block else '-out')
        num = lambda k: (lambda r: float(r.group(1)) if r else None)(re.search(r'lv2:%s\s+(-?[0-9.]+)' % k, block))
        out.append(dict(index=int(m.group(1)), symbol=m.group(2), name=m.group(3), kind=kind,
                        default=num('default'), minimum=num('minimum'), maximum=num('maximum')))
    return sorted(out, key=lambda p: p['index'])

def enum_of(path):
    src = open(path).read(); body = src[src.index('enum {\n    P_IN = 0,'):]; body = body[:body.index('N_PORTS')]
    value = {}; nxt = 0; noted = []
    for line in body.split('\n')[1:]:
        m = re.match(r'\s*(P_\w+)(?:\s*=\s*([^,]+))?,\s*(?:/\*\s*(\d+)?)?', line)
        if not m: continue
        if m.group(2):
            e = re.sub(r'P_\w+', lambda k: str(value[k.group(0)]), m.group(2)); nxt = int(eval(e, {}))
        value[m.group(1)] = nxt
        if m.group(3): noted.append((m.group(1), int(m.group(3)), nxt))
        nxt += 1
    return nxt, noted

n_enum, noted = enum_of(os.path.join(ROOT, 'src', 'mfx.c'))
for name, written, real in noted:
    if written != real: bad.append('src/mfx.c: %s is port %d, its comment says %d' % (name, real, written))

all_ports = []
for path in sys.argv[1:]:
    P = ports_of(path); all_ports.append(P)
    if [p['index'] for p in P] != list(range(len(P))): bad.append('%s: indexes are not 0..%d without a gap' % (path, len(P) - 1))
    for key in ('symbol', 'name'):
        seen = {}
        for p in P:
            if p[key] in seen: bad.append('%s: %s "%s" twice (ports %d and %d)' % (path, key, p[key], seen[p[key]], p['index']))
            seen[p[key]] = p['index']
    for p in P:
        if None not in (p['default'], p['minimum'], p['maximum']) and not p['minimum'] <= p['default'] <= p['maximum']:
            bad.append('%s: %s default %g outside %g..%g' % (path, p['symbol'], p['default'], p['minimum'], p['maximum']))
    if len(P) != n_enum: bad.append('%s: %d ports, the enum of src/mfx.c has %d' % (path, len(P), n_enum))
for path, P in zip(sys.argv[2:], all_ports[1:]):
    for a, b in zip(all_ports[0], P):
        if (a['symbol'], a['kind']) != (b['symbol'], b['kind']):
            bad.append('%s: port %d is %s (%s), %s has %s (%s)' % (path, b['index'], b['symbol'], b['kind'], sys.argv[1], a['symbol'], a['kind'])); break

for b in bad: print('PORTS: ' + b)
if bad: sys.exit(1)
print('ports: %d in the source, %s; %d index comments agree' % (n_enum, ', '.join('%d in %s' % (len(P), os.path.basename(f)) for f, P in zip(sys.argv[1:], all_ports)), len(noted)))

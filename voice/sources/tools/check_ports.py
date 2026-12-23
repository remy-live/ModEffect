#!/usr/bin/env python3
"""check_ports.py mono.ttl stereo.ttl : the two descriptors against src/voice.c and src/programs.h.

  - each descriptor: indexes 0..n-1 without a gap, symbols and names unique, default within minimum..maximum
  - the control table of src/voice.c (ctl_spec): the same controls as the descriptor, in the same
    order, with the same symbol, minimum, maximum and default
  - the numbers written in the ControlIndex enum are the place of each control in that table
  - ctl_is_out (src/programs.h) marks exactly the outputs of the descriptor
  - mono and stereo: the same controls, two audio ports against four

Ports are only ever added at the end; this is what notices a slip."""
import re, sys, os
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = []

def ports_of(path):
    text = open(path).read(); out = []
    for block in re.split(r'\]\s*[,;.]\s*\[?', text):
        m = re.search(r'lv2:index\s+(\d+)\s*;\s*lv2:symbol\s+"([^"]+)"\s*;\s*lv2:name\s+"([^"]*)"', block)
        if not m: continue
        kind = ('audio' if 'lv2:AudioPort' in block else 'atom' if 'atom:AtomPort' in block else 'control') + \
               ('-in' if 'lv2:InputPort' in block else '-out')
        num = lambda k: (lambda r: float(r.group(1)) if r else None)(re.search(r'lv2:%s\s+(-?[0-9.]+)' % k, block))
        out.append(dict(index=int(m.group(1)), symbol=m.group(2), name=m.group(3), kind=kind,
                        default=num('default'), minimum=num('minimum'), maximum=num('maximum')))
    return sorted(out, key=lambda p: p['index'])

def table_of(src):
    body = src[src.index('static const CtlSpec ctl_spec[CTL_COUNT] = {'):]; body = body[:body.index('\n};')]
    consts = dict(re.findall(r'#define\s+(\w+)\s+(-?[0-9.]+)f?\s', src))
    rows = []
    for sym, lo, hi, df in re.findall(r'\{\s*"(\w+)",\s*([^,]+),\s*([^,]+),\s*([^}]+?)\s*\}', body):
        val = lambda t: float(consts.get(t.strip(), t.strip()).rstrip('f'))
        rows.append((sym, val(lo), val(hi), val(df)))
    return rows

def enum_of(src):
    body = src[src.index('typedef enum {\n    CTL_PROGRAM'):]; body = body[:body.index('} ControlIndex;')]
    return {n: int(v) for n, v in re.findall(r'(CTL_\w+)\s*=\s*(\d+)', body)}

def outs_of(src):
    body = src[src.index('static const uint8_t ctl_is_out[CTL_COUNT] = {'):]; body = body[:body.index('};')]
    body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
    return [int(x) for x in re.findall(r'\b([01])\s*,', body)]

voice = open(os.path.join(ROOT, 'src', 'voice.c')).read()
table = table_of(voice); enum = enum_of(voice); outs = outs_of(open(os.path.join(ROOT, 'src', 'programs.h')).read())
if enum.get('CTL_COUNT') != len(table): bad.append('CTL_COUNT is %s, the table has %d lines' % (enum.get('CTL_COUNT'), len(table)))
if len(outs) != len(table): bad.append('ctl_is_out has %d entries, the table %d' % (len(outs), len(table)))
by_symbol = {s: i for i, (s, _, _, _) in enumerate(table)}
noted = 0
for name, value in enum.items():
    sym = name[4:].lower()
    if sym in by_symbol:
        noted += 1
        if by_symbol[sym] != value: bad.append('%s = %d but "%s" is line %d of the table' % (name, value, sym, by_symbol[sym]))

sets = []
for path in sys.argv[1:]:
    ports = ports_of(path); name = os.path.basename(path)
    if [p['index'] for p in ports] != list(range(len(ports))): bad.append('%s: the indexes are not 0..%d' % (name, len(ports) - 1))
    for key in ('symbol', 'name'):
        seen = {}
        for p in ports:
            if p[key] in seen: bad.append('%s: %s "%s" twice (%d and %d)' % (name, key, p[key], seen[p[key]], p['index']))
            seen[p[key]] = p['index']
    audio = [p for p in ports if p['kind'].startswith('audio')]; ctl = ports[len(audio):]
    if any(p['kind'].startswith('audio') for p in ctl): bad.append('%s: an audio port after the controls' % name)
    if len(ctl) != len(table): bad.append('%s: %d controls, the table has %d' % (name, len(ctl), len(table)))
    for p, (sym, lo, hi, df), out in zip(ctl, table, outs):
        where = '%s: %d %s' % (name, p['index'], p['symbol'])
        if p['symbol'] != sym: bad.append('%s is "%s" in the table' % (where, sym)); continue
        if p['kind'].endswith('-out') != bool(out): bad.append('%s: direction, ctl_is_out says %d' % (where, out))
        if p['kind'].startswith('atom'): continue
        for key, want in (('minimum', lo), ('maximum', hi), ('default', df)):
            if p[key] is None or abs(p[key] - want) > 1e-6 * max(1.0, abs(want)): bad.append('%s: %s %s, the table says %g' % (where, key, p[key], want))
        if p['default'] is not None and not (p['minimum'] <= p['default'] <= p['maximum']): bad.append('%s: default outside its range' % where)
    sets.append((name, len(audio), [(p['symbol'], p['kind']) for p in ctl]))
if len(sets) == 2:
    if (sets[0][1], sets[1][1]) != (2, 4): bad.append('audio ports: %d and %d, expected 2 (mono) and 4 (stereo)' % (sets[0][1], sets[1][1]))
    if sets[0][2] != sets[1][2]: bad.append('mono and stereo do not have the same controls')

if bad:
    print('check_ports: %d problem(s)' % len(bad)); print('\n'.join('  ' + b for b in bad[:40])); sys.exit(1)
print('check_ports: %d controls in the source and in %s; %d enum values agree with the table' % (len(table), ' and '.join(s[0] for s in sets), noted))

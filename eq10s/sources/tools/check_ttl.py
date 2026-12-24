#!/usr/bin/env python3
"""check_ttl.py bundle : the four Turtle files parse, and the descriptor agrees with plugin.c.

A manifest that parses while the descriptor does not gives a plugin listed with no ports ("Error adding
effect"); a port enum out of step with the descriptor gives a setting that does another's job. Ports are
only ever added at the end: this is what notices one that was not."""
import sys, os, re, rdflib
B = sys.argv[1]; bad = []
# the descriptor carries the bundle's name: eq10s.ttl, or eq10sub.ttl in the edition for a sub-page
DESC = os.path.basename(os.path.normpath(B)).replace('.lv2', '') + '.ttl'
for f in ('manifest.ttl', DESC, 'presets.ttl', 'modgui.ttl'):
    try: g = rdflib.Graph(); g.parse(os.path.join(B, f), format='turtle')
    except Exception as e: bad.append('%s does not parse: %s' % (f, str(e).split('\n')[0]))
g = rdflib.Graph(); g.parse(os.path.join(B, DESC), format='turtle')
L = rdflib.Namespace('http://lv2plug.in/ns/lv2core#')
ports = sorted((int(i), str(g.value(p, L['symbol'])), g.value(p, L['minimum']), g.value(p, L['maximum']), g.value(p, L['default']))
               for p, i in g.subject_objects(L['index']) if (None, L['port'], p) in g)
if [p[0] for p in ports] != list(range(len(ports))): bad.append('the indexes are not 0..%d' % (len(ports) - 1))
if len({p[1] for p in ports}) != len(ports): bad.append('a symbol is used twice')
for i, sym, lo, hi, df in ports:
    if None not in (lo, hi, df) and not (float(lo) <= float(df) <= float(hi)): bad.append('%d %s: default outside its range' % (i, sym))
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'eq10s.lv2', 'plugin.c')).read()   # one source, both editions
enum = src[src.index('enum {\n    PORT_IN1 = 0'):]; enum = enum[:enum.index('};')]
want = (['in', 'out', 'in2', 'out2', 'sw1', 'sw2', 'enc1', 'enc2', 'enc3', 'bypass', 'volume', 'input', 'link', 'preset', 'store']
        + ['%s_%d' % (k, b) for k in ('gain', 'q', 'gain2', 'q2') for b in range(1, 11)]
        + ['cur_band', 'cur_gain', 'cur_q', 'w_state', 'w_sends', 'fact_1', 'fact_2', 'pn_show'] + ['pn1_%d' % k for k in range(16)])
m = re.search(r'PORT_COUNT\s*/\*\s*(\d+)\s*\*/', enum)
if not m or int(m.group(1)) != len(want): bad.append('PORT_COUNT in plugin.c is not %d' % len(want))
for i, w in enumerate(want):
    have = ports[i][1] if i < len(ports) else '(absent)'
    if have != w: bad.append('index %d: expected %s, the descriptor says %s' % (i, w, have))
if len(ports) != len(want): bad.append('%d ports in the descriptor, %d expected' % (len(ports), len(want)))
if bad: print('check_ttl: %d problem(s)' % len(bad)); print('\n'.join('  ' + b for b in bad)); sys.exit(1)
print('check_ttl: the four Turtle files parse; %d ports, in the order of plugin.c' % len(ports))

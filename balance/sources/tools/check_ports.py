#!/usr/bin/env python3
"""check_ports.py descriptor.ttl source.c : the descriptor against the source.

  - the descriptor parses (rdflib); indexes 0..n-1 without a hole, symbols unique, default inside its range
  - the port enum of the source (it starts at `P_IN1 = 0`) has as many names, and the audio and control
    ports sit where the descriptor says (in*/out* first)

A mistake here shows as a setting that does nothing, or does another's job. Ports are only ever added at
the end; this is what notices one that was not."""
import re, sys, rdflib
ttl, src = sys.argv[1], open(sys.argv[2]).read()
bad = []
g = rdflib.Graph(); g.parse(ttl, format='turtle')
L = rdflib.Namespace('http://lv2plug.in/ns/lv2core#')
ports = sorted((int(i), str(g.value(p, L['symbol'])), g.value(p, L['minimum']), g.value(p, L['maximum']), g.value(p, L['default']))
               for p, i in g.subject_objects(L['index']) if (None, L['port'], p) in g)
if [p[0] for p in ports] != list(range(len(ports))): bad.append('the indexes are not 0..%d' % (len(ports) - 1))
if len({p[1] for p in ports}) != len(ports): bad.append('a symbol is used twice')
for i, sym, lo, hi, df in ports:
    if None not in (lo, hi, df) and not (float(lo) <= float(df) <= float(hi)): bad.append('%d %s: default outside its range' % (i, sym))
enum = src[src.index('P_IN1 = 0'):]; enum = enum[:enum.index('};')]
names = [t.strip().split('=')[0].strip() for line in enum.splitlines() for t in line.split('/*')[0].split(',') if t.strip()]
names = [n for n in names if n != 'N_PORTS']
if len(names) != len(ports): bad.append('%d ports in the source, %d in the descriptor' % (len(names), len(ports)))
for n, p in zip(names, ports):
    if n[2:].lower() != p[1]: bad.append('%d: %s in the source, "%s" in the descriptor' % (p[0], n, p[1]))
for b in bad: print('check_ports:', b)
if bad: sys.exit(1)
print('check_ports: %s parses; %d ports, same names and same order as the source' % (ttl.split('/')[-1], len(ports)))

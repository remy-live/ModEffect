#!/usr/bin/env python3
"""ports file for dbench from a .ttl: index, a/c/v/t (audio, control, cv, atom), i/o, default"""
import sys, rdflib
g = rdflib.Graph(); g.parse(sys.argv[1], format='turtle')
L = rdflib.Namespace('http://lv2plug.in/ns/lv2core#'); RDF = rdflib.RDF
rows = []
ports = set(g.objects(None, L['port']))
for p, i in g.subject_objects(L['index']):
    if p not in ports: continue
    types = {str(t).split('#')[-1] for t in g.objects(p, RDF.type)}
    k = 'a' if 'AudioPort' in types else 'v' if 'CVPort' in types else 'm' if 'AtomPort' in types else 'c'
    d = g.value(p, L['default'])
    rows.append((int(i), k, 'i' if 'InputPort' in types else 'o', float(d) if d is not None else 0.0, str(g.value(p, L['symbol']))))
for r in sorted(rows): print(*r)

#!/usr/bin/env python3
"""ranges.py ttl : index symbol min max default flags, one control input a line"""
import sys, rdflib
g = rdflib.Graph(); g.parse(sys.argv[1], format='turtle')
L = rdflib.Namespace('http://lv2plug.in/ns/lv2core#')
rows = []
ports = set(g.objects(None, L['port']))
for p, i in g.subject_objects(L['index']):
    if p not in ports: continue
    ty = {str(t).split('#')[-1] for t in g.objects(p, rdflib.RDF.type)}
    if 'ControlPort' not in ty or 'InputPort' not in ty: continue
    pp = {str(t).split('#')[-1] for t in g.objects(p, L['portProperty'])}
    f = lambda k: float(g.value(p, L[k]) or 0)
    rows.append((int(i), str(g.value(p, L['symbol'])), f('minimum'), f('maximum'), f('default'), ','.join(sorted(pp)) or '-'))
for r in sorted(rows): print(*r)

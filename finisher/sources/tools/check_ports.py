#!/usr/bin/env python3
"""check_ports.py finisher.ttl : le descripteur contre src/finisher.c.

  - le descripteur : index 0..n-1 sans trou, symboles uniques, défaut entre minimum et maximum
  - l'enum des ports de src/finisher.c nomme les mêmes ports, dans le même ordre

Une erreur se voit comme un réglage qui ne fait rien, ou qui fait le travail d'un autre. Les ports ne sont
jamais qu'ajoutés à la fin ; ceci remarque celui qui ne l'a pas été."""
import re, sys, os
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = []
text = open(sys.argv[1]).read()
ports = []
for m in re.finditer(r'lv2:index (\d+) ;\s*lv2:symbol "([^"]+)"', text):
    block = text[m.start():text.find(']', m.start())]
    num = lambda k: (lambda r: float(r.group(1)) if r else None)(re.search(r'lv2:%s\s+(-?[0-9.]+)' % k, block))
    ports.append((int(m.group(1)), m.group(2), num('minimum'), num('maximum'), num('default')))
ports.sort()
if [p[0] for p in ports] != list(range(len(ports))): bad.append('les index ne font pas 0..%d' % (len(ports) - 1))
seen = {}
for i, sym, lo, hi, df in ports:
    if sym in seen: bad.append('symbole "%s" deux fois (%d et %d)' % (sym, seen[sym], i))
    seen[sym] = i
    if df is not None and lo is not None and hi is not None and not (lo <= df <= hi): bad.append('%d %s : défaut hors de sa plage' % (i, sym))

src = open(os.path.join(ROOT, 'src', 'finisher.c')).read()
enum = src[src.index("enum {\n    P_IN = 0,"):]; enum = enum[:enum.index("};")]
names = []
for line in enum.splitlines()[1:]:
    for tok in line.split("/*")[0].split(","):
        m = re.match(r"^(P2?_[A-Z0-9_]+)(\s*=.*)?$", tok.strip())
        if not m: continue
        name = m.group(1)
        if name == "P_PN1_0": names += ["pn1_%d" % k for k in range(16)]
        elif name == "P_PN1_15": pass
        elif name.startswith("P2_"): names.append(name[3:].lower() + "2")      # la voie B : le même nom, suivi de 2
        else: names.append(name[2:].lower())
for i, want in enumerate(names):
    have = ports[i][1] if i < len(ports) else "(absent)"
    if have != want: bad.append('index %d : le source dit %s, le descripteur %s' % (i, want, have))
if len(names) != len(ports): bad.append('%d ports dans le source, %d dans le descripteur' % (len(names), len(ports)))
if bad:
    print('check_ports : %d problème(s)' % len(bad)); print('\n'.join('  ' + b for b in bad[:40])); sys.exit(1)
print('check_ports : %d ports dans le source et dans %s, mêmes noms, même ordre' % (len(names), os.path.basename(sys.argv[1])))

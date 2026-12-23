#!/usr/bin/env python3
"""Le descripteur et le code doivent nommer les ports DANS LE MEME ORDRE.
Un decalage se voit par un reglage qui ne fait rien, ou qui en fait un autre."""
import re, sys
from kit_ports import KIT, BLOCK

ttl = open("trio.ttl").read().split("\n<http://moddevices.com/plugins/remy/trio-ecran#grp_")[0]   # sans les groupes
pairs = re.findall(r'lv2:index (\d+) ;\s*\n?\s*lv2:symbol "([^"]+)"', ttl)
ttl_sym = {int(i): s for i, s in pairs}

c = open("trio.c").read()
enum = c[c.index("enum {\n    P_IN = 0,"):]
enum = enum[:enum.index("};")]
names, idx = [], 0
for line in enum.splitlines():
    line = line.split("/*")[0].strip().rstrip(",")
    m = re.match(r"^(P_[A-Z0-9_]+)(\s*=.*)?$", line)
    if not m:
        continue
    name = m.group(1)
    if name == "P_COUNT":
        break
    if name == "P_SND_BASE":
        for lab, key, fam in KIT:
            for pre in BLOCK:
                names.append((idx, "%s_%s" % (pre, key))); idx += 1
        continue
    if name == "P_G_LANE":
        for k in range(6):
            for suf in ("", "a", "b"):
                names.append((idx, "g_lane%d%s" % (k, suf)))
                idx += 1
        continue
    names.append((idx, name[2:].lower()))
    idx += 1

bad = 0
# l'ordre du kit dans perc_kit.h doit etre celui de kit_ports.py
hdr = re.findall(r'\{ kit_\w+_pcm, \d+, "([^"]+)" \}', open("perc_kit.h").read())
if hdr != [k[0] for k in KIT]:
    print("  ECART de kit : perc_kit.h %s / kit_ports.py %s" % (hdr, [k[0] for k in KIT])); bad = 1
for i, n in names:
    t = ttl_sym.get(i, "(absent)")
    if not (t == n or t == n + "_level"):      # egalite exacte partout depuis BUILD34
        print("  ECART index %d : code %-14s descripteur %s" % (i, n, t))
        bad = 1
if len(ttl_sym) != len(names):
    print("  ECART de nombre : code %d ports, descripteur %d" % (len(names), len(ttl_sym)))
    bad = 1
print("  PORTS OK (%d)" % len(names) if not bad else "  PORTS EN DESACCORD")
sys.exit(bad)

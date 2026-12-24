#!/usr/bin/env python3
"""Programmatic port check: continuous indices, no duplicate symbol or name,
descriptor and C enumeration of the same size and in the same order,
defaults inside bounds."""

import re, sys, os

here = os.path.dirname(os.path.abspath(__file__))
ttl  = open(os.path.join(here, "dwarf-tuner-screen.lv2/dwarf-tuner.ttl")).read()
c    = open(os.path.join(here, "dwarf-tuner.c")).read()

fail = []

blocks = re.split(r"\]\s*,?\s*\[", ttl.split("lv2:port", 1)[1])
ports = []
for b in blocks:
    def g(k, cast=str):
        m = re.search(r'lv2:%s\s+"([^"]*)"' % k, b) or \
            re.search(r"lv2:%s\s+(-?[\w.]+)" % k, b)
        if not m:
            return None
        v = m.group(1).strip('"')
        try:
            return cast(v)
        except ValueError:
            return None
    idx = g("index", int)
    sym = g("symbol")
    if idx is None or sym is None:
        continue
    ports.append(dict(index=idx, symbol=sym, name=g("name"),
                      default=g("default", float),
                      minimum=g("minimum", float),
                      maximum=g("maximum", float)))

ports.sort(key=lambda p: p["index"])

if [p["index"] for p in ports] != list(range(len(ports))):
    fail.append("port indices are not continuous from 0: %s"
                % [p["index"] for p in ports])

for key in ("symbol", "name"):
    seen = {}
    for p in ports:
        v = p[key]
        if v in seen:
            fail.append("duplicate %s %r at indices %d and %d"
                        % (key, v, seen[v], p["index"]))
        seen[v] = p["index"]

for p in ports:
    d, lo, hi = p["default"], p["minimum"], p["maximum"]
    if None not in (d, lo, hi) and not (lo <= d <= hi):
        fail.append("port %s default %g outside [%g, %g]" % (p["symbol"], d, lo, hi))

m = re.search(r"typedef enum \{(.*?)\} PortIndex;", c, re.S)
if not m:
    fail.append("PortIndex enumeration not found in dwarf-tuner.c")
    names = []
else:
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    names = [x.strip().split("=")[0].strip()
             for x in body.replace("\n", "").split(",") if x.strip()]
    names = [n for n in names if n and n != "PORT_COUNT"]
    # the page's name is sixteen ports written as a range: PORT_PN1_0 ... PORT_PN1_15
    if "PORT_PN1_0" in names and "PORT_PN1_15" in names:
        i = names.index("PORT_PN1_0")
        names[i:i + 2] = ["PORT_PN1_%d" % k for k in range(16)]

if len(names) != len(ports):
    fail.append("enumeration has %d entries, descriptor has %d ports"
                % (len(names), len(ports)))
else:
    for n, p in zip(names, ports):
        expected = {"mode": "PORT_MODE"}.get(p["symbol"], "PORT_" + p["symbol"].upper())
        if n != expected:
            fail.append("index %d: enumeration says %s, descriptor says %s"
                        % (p["index"], n, p["symbol"]))

print("%d ports checked" % len(ports))
for p in ports:
    print("  %d  %-8s  %s" % (p["index"], p["symbol"], p["name"]))

if fail:
    print("\nFAIL")
    for f in fail:
        print("  " + f)
    sys.exit(1)
print("\nport check ok")

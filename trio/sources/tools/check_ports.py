#!/usr/bin/env python3
"""check_ports.py trio.ttl : the descriptor against src/trio.c and src/perc_kit.h.

  - the descriptor: indexes 0..n-1 without a gap, symbols unique, default within minimum..maximum
  - the port enum of src/trio.c names the same ports in the same order
  - the kit of src/perc_kit.h is in the order of the sixteen blocks of six ports

A slip shows as a setting that does nothing, or does another's job. Ports are only ever
added at the end; this is what notices one that was not."""
import re, sys, os
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = []
# the sounds: the name the kit gives them, and the key their ports carry (kept since the first
# kit, so that settings and MIDI pads already assigned follow)
KIT = [("KICK", "kick"), ("KICK AC", "kick_ac"), ("STOMP", "stomp"), ("SNARE", "snare"), ("RIM", "rim"),
       ("SIDESTK", "sidestick"), ("SLAP", "cajon_slap"), ("TAMB", "tambour"), ("TAMB 2", "tambour2"),
       ("MARACA", "maraca"), ("HAT", "hat"), ("HATLOFI", "hat_lofi"), ("COWBELL", "cowbell"),
       ("CRASH", "crash"), ("CLAP", "clap"), ("FINGERS", "doigts")]
BLOCK = ("pad", "vol", "pitch", "decay", "tone", "mute")
LANES = 6

text = open(sys.argv[1]).read().split("\n<http://moddevices.com/plugins/remy/trio-ecran#grp_")[0]   # the groups come after the ports
ports = []
for m in re.finditer(r'lv2:index (\d+) ;\s*lv2:symbol "([^"]+)"', text):
    block = text[m.start():text.find(']', m.start())]
    num = lambda k: (lambda r: float(r.group(1)) if r else None)(re.search(r'lv2:%s\s+(-?[0-9.]+)' % k, block))
    ports.append((int(m.group(1)), m.group(2), num('minimum'), num('maximum'), num('default')))
ports.sort()
if [p[0] for p in ports] != list(range(len(ports))): bad.append('the indexes are not 0..%d' % (len(ports) - 1))
seen = {}
for i, sym, lo, hi, df in ports:
    if sym in seen: bad.append('symbol "%s" twice (%d and %d)' % (sym, seen[sym], i))
    seen[sym] = i
    if df is not None and lo is not None and hi is not None and not (lo <= df <= hi): bad.append('%d %s: default outside its range' % (i, sym))

src = open(os.path.join(ROOT, 'src', 'trio.c')).read()
enum = src[src.index("enum {\n    P_IN = 0,"):]; enum = enum[:enum.index("};")]
names = []
for line in enum.splitlines():
    m = re.match(r"^(P_[A-Z0-9_]+)(\s*=.*)?$", line.split("/*")[0].strip().rstrip(","))
    if not m or m.group(1) == "P_COUNT": continue
    name = m.group(1)
    if name == "P_SND_BASE": names += ["%s_%s" % (pre, key) for _, key in KIT for pre in BLOCK]
    elif name == "P_G_LANE": names += ["g_lane%d%s" % (k, suf) for k in range(LANES) for suf in ("", "a", "b")]
    elif name == "P_PN1_0": names += ["pn1_%d" % k for k in range(16)]
    elif name == "P_PN1_15": pass
    else: names.append(name[2:].lower())
for i, want in enumerate(names):
    have = ports[i][1] if i < len(ports) else "(absent)"
    if have != want and have != want + "_level": bad.append('index %d: the source says %s, the descriptor %s' % (i, want, have))
if len(names) != len(ports): bad.append('%d ports in the source, %d in the descriptor' % (len(names), len(ports)))

kit = re.findall(r'\{ kit_\w+_pcm, \d+, "([^"]+)" \}', open(os.path.join(ROOT, 'src', 'perc_kit.h')).read())
if kit != [k[0] for k in KIT]: bad.append('the kit of perc_kit.h is %s, the port blocks are for %s' % (kit, [k[0] for k in KIT]))

if bad:
    print('check_ports: %d problem(s)' % len(bad)); print('\n'.join('  ' + b for b in bad[:40])); sys.exit(1)
print('check_ports: %d ports in the source and in %s, the kit in the order of its port blocks' % (len(names), os.path.basename(sys.argv[1])))

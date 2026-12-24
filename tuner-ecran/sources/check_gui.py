#!/usr/bin/env python3
"""Checks the modgui against every rule we measured on the real machine.

- every class selector in the stylesheet exists LITERALLY in the template
  ({{{cns}}} classes are rewritten at load time and never match a sheet)
- each jack carries the four mandatory markers of the official template,
  with a symbol that exists in the descriptor, and is a direct child of
  the root (a positioned ancestor would hijack its placement)
- the drag handle is present and unstyled
- every monitoredOutputs symbol is an OUTPUT port of the descriptor
- no element that our script drives claims mod-role="input-control-port"
- the face is pointer-events:none so the handle and jacks stay reachable
"""
import re, sys, os

here = os.path.dirname(os.path.abspath(__file__))
B = os.path.join(here, "dwarf-tuner-screen.lv2")
html = open(os.path.join(B, "modgui/icon-dwarf-tuner.html")).read()
# the settings panel (BUILD11) is a template too: its classes count
if os.path.exists(os.path.join(B, "modgui/settings.html")): html += open(os.path.join(B, "modgui/settings.html")).read()
css  = open(os.path.join(B, "modgui/style-dwarf-tuner.css")).read()
js   = open(os.path.join(B, "modgui/script-dwarf-tuner.js")).read()
ttl  = open(os.path.join(B, "dwarf-tuner.ttl")).read()
mg   = open(os.path.join(B, "modgui.ttl")).read()

fail = []

# ---- ports from the descriptor ----
ports = {}
for blk in re.split(r"\]\s*,?\s*\[", ttl.split("lv2:port", 1)[1]):
    sym = re.search(r'lv2:symbol\s+"([^"]+)"', blk)
    if not sym:
        continue
    kind = "audio" if "lv2:AudioPort" in blk else "control"
    direction = "out" if "lv2:OutputPort" in blk else "in"
    ports[sym.group(1)] = (kind, direction)

# ---- css selectors vs template classes ----
classes = set()
for m in re.finditer(r'class="([^"]*)"', html):
    for c in m.group(1).split():
        if "{{{" not in c:
            classes.add(c)
# selectors live OUTSIDE rule bodies; decimals like 0.55 live inside
selectors_only = re.sub(r"\{[^}]*\}", " ", css)
selectors_only = re.sub(r"/\*.*?\*/", " ", selectors_only, flags=re.S)
# classes the script itself toggles are legitimate even if absent from the template
runtime = set()
for m in re.finditer(r"(?:addClass|removeClass)\s*\(\s*'([^']*)'", js):
    runtime.update(m.group(1).split())
for sel in set(re.findall(r"\.([A-Za-z_][A-Za-z0-9_-]*)", selectors_only)):
    if sel not in classes and sel not in runtime and sel != "on":
        fail.append("stylesheet selects .%s which is neither in the template nor set by the script" % sel)

# ---- jacks ----
for role, cls, img in (("input-audio-port", "mod-input", "mod-pedal-input-image"),
                       ("output-audio-port", "mod-output", "mod-pedal-output-image")):
    m = re.search(r'<div class="%s %s-disconnected"[^>]*mod-role="%s"[^>]*mod-port-symbol="([^"]+)"[^>]*>\s*<div class="%s">'
                  % (cls, cls, role, img), html)
    if not m:
        fail.append("jack markup for %s does not follow the official template" % role)
    else:
        sym = m.group(1)
        if "{{" not in sym and sym not in ports:
            fail.append("jack %s names unknown port %s" % (role, sym))

# jack containers must be direct children of the root
root_children = re.findall(r'\n    <div class="([^"]*)"', html)
for need in ("mod-pedal-input", "mod-pedal-output"):
    if not any(need in c for c in root_children):
        fail.append("%s is not a direct child of the root" % need)

# ---- drag handle ----
if 'mod-role="drag-handle" class="mod-drag-handle"' not in html:
    fail.append("drag handle missing or not written like the published plugins")
# only its SIZE belongs to pedals.css; a stacking order (z-index) is harmless
for body in re.findall(r"\.mod-drag-handle\s*\{([^}]*)\}", css):
    props = [d.split(":")[0].strip() for d in body.split(";") if d.strip()]
    if any(p != "z-index" for p in props):
        fail.append("drag handle must stay unstyled: pedals.css sizes it")

# ---- monitored outputs ----
for sym in re.findall(r'lv2:symbol\s+"([^"]+)"', mg):
    if sym not in ports:
        fail.append("monitoredOutputs names unknown port %s" % sym)
    elif ports[sym][1] != "out":
        fail.append("monitoredOutputs names %s which is not an output" % sym)
    if "'%s'" % sym not in js:
        fail.append("script never handles monitored output %s" % sym)

# ---- script-driven widgets must not claim MOD's input role ----
for m in re.finditer(r'mod-role="dwt-[^"]*"[^>]*mod-role="input-control-port"', html):
    fail.append("a script-driven element also claims input-control-port: %s" % m.group(0)[:60])

# ---- input widgets name real input ports ----
for m in re.finditer(r'mod-role="input-control-(?:port|value)"[^>]*mod-port-symbol="([^"]+)"', html):
    sym = m.group(1)
    if sym not in ports or ports[sym] != ("control", "in"):
        fail.append("widget bound to %s which is not a control input" % sym)

# ---- face must not swallow pointer events ----
if not re.search(r"\.dwt-face\s*\{[^}]*pointer-events:\s*none", css):
    fail.append("the face must be pointer-events:none")

print("%d ports, %d template classes, %d monitored outputs"
      % (len(ports), len(classes), len(re.findall(r"lv2:symbol", mg))))
if fail:
    print("\nFAIL")
    for f in fail:
        print("  " + f)
    sys.exit(1)
print("\ngui check ok")

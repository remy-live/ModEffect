#!/usr/bin/env python3
"""Garde-fous du modgui, chacun ne d'une erreur mesuree sur la machine."""
import re, subprocess, sys
bad = []
html = open("modgui/icon-trio.html").read() + open("modgui/settings-trio.html").read()   # BUILD35 : gabarit de reglages aussi
css = re.sub(r"/\*.*?\*/", "", open("modgui/style-trio.css").read(), flags=re.S)
js = open("modgui/script-trio.js").read()
mg = open("modgui.ttl").read()
ttl = open("trio.ttl").read()
man = open("manifest.ttl").read()

# 1. toute classe de la feuille existe en dur dans le gabarit ou est posee par le script
classes = set(re.findall(r'class="([^"]+)"', html))
present = set(w for c in classes for w in c.split())
present |= set(re.findall(r'"(trio-[a-z0-9-]+)"', js)) | set(re.findall(r'(trio-[a-z0-9-]+)', js))
present |= {"trio-m0", "trio-m1", "trio-m2", "trio-m3", "selected", "on", "off", "mod-enumerated-list", "mod-pedal", "mod-light"}
present |= {"trio-f-" + f for f in ["kick", "snare", "metal", "cym", "skin", "wood"]}  # poses par FAMILLE
for sel in set(re.findall(r'\.(trio-[a-z0-9-]+)', css)):
    if sel not in present: bad.append("classe CSS sans element : " + sel)
if "{{{cns}}}-" in css: bad.append("la feuille vise une classe templatee")
# 2. poignee sous la facade, facade transparente a la souris
if not re.search(r'\.trio-handle\s*\{\s*z-index:\s*1', css): bad.append("poignee pas a z-index 1")
if "pointer-events: none" not in css.split(".trio-face")[1][:400]: bad.append("facade pas en pointer-events:none")
# 3. prises au balisage officiel
for role, img in [("input-audio-port", "mod-pedal-input-image"), ("output-audio-port", "mod-pedal-output-image"),
                  ("output-midi-port", "mod-pedal-output-image")]:
    if not re.search(r'mod-role="%s" mod-port-symbol="\{\{symbol\}\}">\s*<div class="%s">' % (role, img), html):
        bad.append("prise mal balisee : " + role)
# 4. chaque widget designe un port d'entree existant
syms = set(re.findall(r'lv2:symbol "([^"]+)"', ttl))
for s in re.findall(r'mod-port-symbol="([a-z_0-9]+)"', html):
    if s not in syms: bad.append("widget sur un port inconnu : " + s)
# 5. options des listes = scalePoints du port
for s in set(re.findall(r'mod-port-symbol="([a-z_0-9]+)" mod-widget="custom-select"', html)):
    blk = [b for b in ttl.split("    [\n") if 'lv2:symbol "%s"' % s in b][0]
    want = sorted(int(v) for v in re.findall(r'rdf:value (-?\d+)', blk))
    if not want:          # port entier sans scalePoint : les options couvrent sa plage
        lo = int(float(re.search(r'lv2:minimum ([-\d.]+)', blk).group(1))); hi = int(float(re.search(r'lv2:maximum ([-\d.]+)', blk).group(1)))
        want = list(range(lo, hi + 1))
    seg = html.split('mod-port-symbol="%s" mod-widget="custom-select"' % s)[1].split('mod-widget=')[0]
    got = sorted(int(v) for v in re.findall(r'mod-port-value="(-?\d+)"', seg))
    if want != got: bad.append("options de %s differentes du descripteur" % s)
# 6. sorties surveillees = ports de sortie de controle, syntaxe [ lv2:symbol ]
outs = re.findall(r'lv2:ControlPort , lv2:OutputPort ;\s*lv2:index \d+ ;\s*lv2:symbol "([^"]+)"', ttl)
mon = re.findall(r'\[ lv2:symbol "([^"]+)" \]', mg)
if sorted(outs) != sorted(mon) or not outs: bad.append("monitoredOutputs != sorties (%d/%d)" % (len(mon), len(outs)))
for s in set(re.findall(r'"(g_[a-z0-9_]+)"', js)) | set(re.findall(r'\.(g_[a-z0-9_]+)', js)):
    if s != "g_lane" and s not in outs: bad.append("le script lit une sortie inconnue : " + s)
# 7. manifeste qui cite le modgui, et declarations
if "<modgui.ttl>" not in man: bad.append("manifeste sans modgui.ttl")
for k in ["iconTemplate", "stylesheet", "javascript", "screenshot", "thumbnail"]:
    if "modgui:" + k not in mg: bad.append("modgui.ttl sans " + k)
# 8. le script s'evalue comme mod-ui le fait
r = subprocess.run(["node", "-e", "var method; eval('method = ' + require('fs').readFileSync('modgui/script-trio.js','utf8')); if (typeof method !== 'function') process.exit(3)"])
if r.returncode: bad.append("le script ne s'evalue pas en fonction")
# 9. le build est ecrit sur la facade et coincide avec le binaire
b = re.search(r'TRIO[A-Z]*_BUILD(\d+)_', open("trio.c").read()).group(1)
if "B%s</span>" % b not in html: bad.append("numero de build absent de la facade (B%s)" % b)
# 10. vignette dans le plafond 256x64 de mod-ui
from PIL import Image
w, h = Image.open("modgui/thumbnail.png").size
if w > 256 or h > 64: bad.append("vignette trop grande")
print("\n".join("  " + x for x in bad) if bad else "  GUI OK")
sys.exit(1 if bad else 0)

#!/usr/bin/env python3
"""Checks the modgui against the rules measured on the machine."""
import re, sys, os, subprocess

fails, warns = [], []
html = open('stage-whammy.lv2/modgui/icon.html').read()
css  = open('stage-whammy.lv2/modgui/style.css').read()
js   = open('stage-whammy.lv2/modgui/gui.js').read()
ttl  = open('stage-whammy.lv2/whammy.ttl').read()

def ck(cond, msg):
    (fails if not cond else warns).append(msg) if not cond else None

# 1. drag handle: declared, and given NO geometry (tuna rule)
ck('mod-role="drag-handle"' in html, "poignee de glissement absente")
m = re.search(r'<div mod-role="drag-handle"[^>]*>', html)
ck(m and 'style' not in m.group(0), "la poignee porte un style en ligne")
for prop in ('width', 'height', 'top', 'left', 'right', 'bottom'):
    ck(not re.search(r'\.mod-drag-handle\s*\{[^}]*%s\s*:' % prop, css),
       "la feuille impose %s a la poignee" % prop)

# 2. jacks: only `top` may be set
for sel in ('mod-pedal-input', 'mod-pedal-output'):
    for blk in re.findall(r'\.%s\s*\{([^}]*)\}' % sel, css):
        for bad in ('left', 'right', 'width'):
            ck(not re.search(r'\b%s\s*:' % bad, blk),
               "%s redefinit %s (pedals.css le possede)" % (sel, bad))

# 3. no duplicated style attribute in a single tag
for tag in re.findall(r'<[a-zA-Z][^>]*>', html):
    ck(tag.count('style=') <= 1, "deux attributs style dans un meme tag: %s" % tag[:60])

# 4. every mod-port-symbol must exist as an INPUT control port
syms = set(re.findall(r'lv2:symbol "([a-z_0-9]+)"', ttl))
for s in set(re.findall(r'mod-port-symbol="([a-z_0-9]+)"', html)):
    ck(s in syms, "mod-port-symbol inconnu du descripteur: %s" % s)

# 5. interactive widgets must be MOD's own (a hand made one gets no clicks)
ck('data-x-fill' in html and 'data-x-needle' in html, "afficheur vivant absent")
for m in re.finditer(r'<(select|input)\b[^>]*>', html):
    ck('mod-role="input-control-port"' in m.group(0), "champ sans mod-role: %s" % m.group(0)[:60])
    ck('mod-widget=' in m.group(0), "champ sans mod-widget: %s" % m.group(0)[:60])

# 6. the script must not try to bind clicks (they die with mod-ui's copy)
for bad in ('.click(', '.on(', 'addEventListener'):
    ck(bad not in js, "le script tente une interaction (%s)" % bad)
# 6b. the one thing it may write: the page's name, a character a port (pn1_0 .. pn1_15), for the drawn screen
writes = [l for l in js.splitlines() if 'set_port_value' in l]
ck(len(writes) == 1 and "base + '_' + i" in writes[0], "le script ecrit un port qui n'est pas le nom de la page")

# 7. build number visible in the gui (cache trap)
ck(re.search(r'>\s*B\d+\s*<', html), "aucun numero de build visible dans le gui")

# 8. height must clear the jack columns: top + jacks*33 + 24
top  = int(re.search(r'\.mod-pedal-input\s*\{[^}]*top:\s*(\d+)px', css).group(1))
h    = int(re.search(r'\.mod-pedal\.stagewhammy\s*\{[^}]*height:\s*(\d+)px', css, re.S).group(1))
need = top + 1 * 33 + 24
ck(h >= need, "pedale trop courte pour ses prises: %d < %d" % (h, need))

# 9. every output port of the descriptor needs its socket in the icon
outs = re.findall(r'lv2:OutputPort[^\]]*?lv2:symbol "([a-z_0-9]+)"', ttl, re.S)
for o in outs:
    if o == 'out':
        ck('mod-role="output-audio-port"' in html, "prise de sortie audio absente de l'icone")

# 10. monitored outputs must use the node syntax, not a bare string
mg = open('stage-whammy.lv2/modgui.ttl').read()
ck('modgui:monitoredOutputs [ lv2:symbol' in mg,
   "monitoredOutputs en chaine nue (syntaxe qui ne marche pas)")

# 11. THE bug of BUILD9: a stylesheet selector that no literal class in
#     the HTML can ever match. {{{cns}}} is replaced at load time by a
#     unique id, so a class written {{{cns}}}-body NEVER matches
#     .stagewhammy-body. Every one of our selectors must correspond to a
#     class that is literally present in the template.
html_classes = set()
for attr in re.findall(r'class="([^"]*)"', html):
    for c in attr.split():
        if '{{{' not in c:
            html_classes.add(c)
css_classes = set(re.findall(r'\.((?:stagewhammy)[a-zA-Z0-9_-]*)', css))
for c in sorted(css_classes):
    ck(c in html_classes,
       "selecteur CSS sans classe litterale dans le HTML: .%s" % c)
# and the other way: a styled-looking class in the html nobody styles
for c in sorted(html_classes):
    if c.startswith('stagewhammy-'):
        warns.append(c) if c not in css_classes else None

# 12. THE bug of BUILD10: no cable could be plugged in or out. A jack is
#     absolutely positioned by pedals.css against the PEDAL; wrapping it
#     in a div with position:relative makes that div its containing block
#     instead, and the jack lands somewhere else. So: jacks must be
#     direct children of the root, and nothing may be painted over them.
root_open = re.search(r'<div class="\{\{\{cns\}\}\}[^"]*mod-pedal[^"]*">', html)
ck(root_open is not None, "racine mod-pedal introuvable")
for jack in ('mod-pedal-input', 'mod-pedal-output'):
    m = re.search(r'<div class="%s">' % jack, html)
    ck(m is not None, "prise %s absente" % jack)
    if m:
        before = html[:m.start()]
        # depth: every div opened and not yet closed before this point
        depth = len(re.findall(r'<div\b', before)) - len(re.findall(r'</div>', before))
        ck(depth == 1, "la prise %s est enveloppee (profondeur %d, attendu 1)" % (jack, depth))
    # and no positioned wrapper class left over
    ck('stagewhammy-jack' not in html, "enveloppe de prise encore presente")

# jacks must sit above the face
def zof(sel):
    m = re.search(r'%s[^{]*\{[^}]*z-index:\s*(\d+)' % re.escape(sel), css)
    return int(m.group(1)) if m else None
zj, zb = zof('.mod-pedal-output'), zof('.stagewhammy-body')
ck(zj is not None and zb is not None and zj > zb,
   "les prises ne sont pas au-dessus de la face (jack=%s, face=%s)" % (zj, zb))

# the face must let the mouse through, or the drag handle never gets a click
ck(re.search(r'\.stagewhammy-body\s*\{[^}]*pointer-events:\s*none', css),
   "la face capte la souris et prive la poignee de ses clics")
ck(re.search(r'pointer-events:\s*auto', css),
   "aucun controle ne reactive les evenements souris")

# 13. THE bug of BUILD10/11, found only by reading mod-ui's own
#     pedal-default template: a socket is not a socket unless it carries
#     mod-role="input-audio-port" / "output-audio-port" AND the symbol of
#     a real port. Mine were decorative divs, so mod-ui had nothing to
#     bind a cable to. The -disconnected class and the inner image div
#     are what pedals.css actually draws.
audio_in  = [s for s in re.findall(r'lv2:AudioPort[^\]]*?lv2:symbol "([a-z_0-9]+)"', ttl, re.S)]
for role, wrap, img, cls in (
        ('input-audio-port',  'mod-pedal-input',  'mod-pedal-input-image',  'mod-input-disconnected'),
        ('output-audio-port', 'mod-pedal-output', 'mod-pedal-output-image', 'mod-output-disconnected')):
    m = re.search(r'<div class="%s">(.*?)</div>\s*</div>' % wrap, html, re.S)
    ck(m is not None, "bloc %s introuvable" % wrap)
    if m:
        inner = m.group(1)
        ck('mod-role="%s"' % role in inner, "prise sans mod-role=%s" % role)
        ck(cls in inner, "prise sans la classe %s" % cls)
        ck(img in inner, "prise sans son div image %s" % img)
        sym = re.search(r'mod-port-symbol="([a-z_0-9]+)"', inner)
        ck(sym is not None, "prise sans mod-port-symbol")
        ck(sym is None or sym.group(1) in syms,
           "la prise pointe un port inexistant: %s" % (sym.group(1) if sym else '?'))


# 14. The images. mod-ui's own main.css caps the thumbnail at 256x64 in
#     BOTH places it appears (plugin carousel, cloud list); anything
#     bigger is scaled down and turns to mush. The screenshot has no cap.
from PIL import Image as _I
mg2 = open('stage-whammy.lv2/modgui.ttl').read()
for key, cap in (('thumbnail', (256, 64)), ('screenshot', None)):
    ck('modgui:%s' % key in mg2, "modgui.ttl ne declare pas de %s" % key)
    p = 'stage-whammy.lv2/modgui/%s.png' % key
    ck(os.path.exists(p), "%s.png absent du bundle" % key)
    if os.path.exists(p) and cap:
        w, h = _I.open(p).size
        ck(w <= cap[0] and h <= cap[1],
           "%s %dx%d depasse le plafond mod-ui %dx%d" % (key, w, h, cap[0], cap[1]))

print("controles GUI: %d echec(s)" % len(fails))
for f in fails:
    print("  ECHEC:", f)
sys.exit(1 if fails else 0)

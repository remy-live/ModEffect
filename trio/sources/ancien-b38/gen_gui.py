#!/usr/bin/env python3
"""TRIO BUILD23 - fabrique modgui/icon-trio.html et modgui.ttl a partir de trio.ttl.

Regles mesurees sur la vraie machine (voir contraintes) :
- la feuille de style n'ecrit QUE contre des classes fixes trio-* ;
- dans la pedalboard seuls les widgets de mod-ui recoivent les clics : on se
  contente de les PLACER et de les HABILLER (input-control-port + mod-widget) ;
- les prises suivent le balisage officiel de pedal-default.html ;
- le numero de build est ecrit sur la facade (piege du cache navigateur).
"""
import re, json
from kit_ports import KIT

# BUILD34 : les listes de sons du script viennent du kit, jamais recopiees a la main
FAM = {"GRAVE": "kick", "PEAU": "snare", "BOIS": "wood", "SECOUE": "skin", "METAL": "metal", "MAINS": "snare"}
js = open("modgui/script-trio.js").read()
sons = [k[0] for k in KIT]
fam = ["cym" if k[1] == "crash" else FAM[k[2]] for k in KIT]
keys = [k[1] for k in KIT]
js = re.sub(r"var SONS = \[[^\]]*\];", "var SONS = " + json.dumps(sons) + ";", js, count=1)
js = re.sub(r"var FAMILLE = \[[^\]]*\];", "var FAMILLE = " + json.dumps(fam) + ";", js, count=1)
if "var CLES = " in js:
    js = re.sub(r"var CLES = \[[^\]]*\];", "var CLES = " + json.dumps(keys) + ";", js, count=1)
else:
    js = js.replace("var MODES = [", "var CLES = " + json.dumps(keys) + ";\n    var MODES = [", 1)
open("modgui/script-trio.js", "w").write(js)

BUILD = "38"
ttl = open("trio.ttl").read()

def port_info(sym):
    for blk in ttl.split("    [\n")[1:]:
        m = re.search(r'lv2:symbol "([^"]+)"', blk)
        if m and m.group(1) == sym:
            sp = re.findall(r'rdfs:label "([^"]*)" ; rdf:value (-?\d+)', blk)
            return [(lab, int(v)) for lab, v in sp]
    raise SystemExit("port absent du descripteur : " + sym)

def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;")

def knob(sym, label, size="m"):
    return f'''
        <div class="trio-knob trio-knob-{size}" data-sym="{sym}">
          <div class="trio-ring"></div><div class="trio-arc"></div>
          <div class="trio-cap" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget-rotation="270"><i class="trio-tick"></i></div>
          <div class="trio-klab">{label}</div>
          <div class="trio-kval" mod-role="input-control-value" mod-port-symbol="{sym}"></div>
        </div>'''

def options(sym):
    return "".join(f'<div class="trio-opt" mod-role="enumeration-option" mod-port-value="{v}">{esc(l)}</div>'
                   for l, v in port_info(sym))

def dropdown(sym, label, wide=""):
    return f'''
        <div class="trio-dd {wide}">
          <div class="trio-ddlab">{label}</div>
          <div class="trio-ddbox" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="custom-select">
            <span class="trio-ddval" mod-role="input-control-value" mod-port-symbol="{sym}"></span><i class="trio-ddarrow"></i>
            <div class="trio-ddlist mod-enumerated-list">{options(sym)}</div>
          </div>
        </div>'''

def segmented(sym, label, cls=""):
    return f'''
        <div class="trio-seg {cls}">
          <div class="trio-ddlab">{label}</div>
          <div class="trio-segbox" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="custom-select">
            <span class="trio-segval" mod-role="input-control-value" mod-port-symbol="{sym}"></span>
            <div class="trio-seglist mod-enumerated-list">{options(sym)}</div>
          </div>
        </div>'''

def toggle(sym, label):
    return f'''
        <div class="trio-tog">
          <div class="trio-toglab">{label}</div>
          <div class="trio-togsw" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="switch"><i class="trio-togknob"></i></div>
        </div>'''

lanes = "".join(f'''
          <div class="trio-lane trio-lane{k}"><div class="trio-lname"></div><div class="trio-cells"></div></div>'''
                for k in range(6))

mode_tabs = "".join(
    f'<div class="trio-tab trio-tab{v}" mod-role="enumeration-option" mod-port-value="{v}">'
    f'<b>{v + 1}</b>{esc(l)}</div>' for l, v in port_info("mode"))

html = f'''<div class="mod-pedal mod-pedal-default {{{{{{cns}}}}}} trio-pedal trio-m0">

  <div mod-role="drag-handle" class="mod-drag-handle trio-handle"></div>

  <div class="trio-face">

    <div class="trio-head">
      <div class="trio-logo"><span class="trio-dots"><i></i><i></i><i></i></span>TRIO</div>
      <div class="trio-sub">PERCUSSION A DEUX PIEDS<span class="trio-build">ECRAN B{BUILD}</span></div>
      <div class="trio-power">
        <div class="trio-plight mod-light on" mod-role="bypass-light"></div>
        <div class="trio-pbtn" mod-role="bypass"></div>
      </div>
    </div>

    <div class="trio-tabs" mod-role="input-control-port" mod-port-symbol="mode" mod-widget="custom-select">
      <span class="trio-tabval" mod-role="input-control-value" mod-port-symbol="mode"></span>
      <div class="trio-tablist mod-enumerated-list">{mode_tabs}</div>
    </div>

    <div class="trio-screen">
      <div class="trio-glass"></div>
      <div class="trio-nolinkmsg"></div>
      <div class="trio-status">
        <span class="trio-badge">PERCU</span>
        <span class="trio-state">PRET</span>
        <span class="trio-pend"></span>
        <span class="trio-meter">4/4 &middot; 100 BPM</span>
      </div>

      <div class="trio-view trio-view-pads">
        <div class="trio-pad trio-pad-l"><div class="trio-padk">GAUCHE</div><div class="trio-padh"></div><div class="trio-padn">KICK</div></div>
        <div class="trio-pad trio-pad-r"><div class="trio-padk">DROITE</div><div class="trio-padh"></div><div class="trio-padn">SUIVANT</div></div>
      </div>

      <div class="trio-view trio-view-grid">
        <div class="trio-lanes">{lanes}
          <div class="trio-empty">FRAPPE A GAUCHE POUR COMMENCER</div>
        </div>
      </div>

      <div class="trio-foot">
        <div class="trio-bars"></div>
        <div class="trio-chord"></div>
      </div>
    </div>

    <div class="trio-panel trio-panel-time">
      <div class="trio-ptitle">TEMPS <span class="trio-pnote">SEQUENCEUR &middot; RYTHMES</span></div>
      <div class="trio-prow">{knob("tempo", "TEMPO", "l")}{knob("sig_num", "TEMPS")}{segmented("sig_den", "UNITE", "trio-seg-den")}{knob("bars", "MESURES")}{knob("metro_level", "METRO")}{knob("master", "VOLUME")}
      </div>
      <div class="trio-prow trio-prow-sync">{segmented("sync", "SYNCHRO LOOPER", "trio-seg-sync")}<div class="trio-syncst"><div class="trio-ddlab">HORLOGE</div><span class="trio-syncv">SEUL</span></div>
      </div>
    </div>

    <div class="trio-panel trio-panel-fav">
      <div class="trio-ptitle">FAVORIS <span class="trio-pnote">SAUVER : SEQUENCEUR &gt; TRANSPORT &gt; DROITE x2</span></div>
      <div class="trio-prow">
        <div class="trio-seg trio-seg-fav">
          <div class="trio-segbox" mod-role="input-control-port" mod-port-symbol="fav_slot" mod-widget="custom-select">
            <span class="trio-segval" mod-role="input-control-value" mod-port-symbol="fav_slot"></span>
            <div class="trio-seglist mod-enumerated-list">{"".join(f'<div class="trio-opt trio-fopt trio-fopt{k}" mod-role="enumeration-option" mod-port-value="{k}"><b>{k}</b><i class="trio-fgeo"></i></div>' for k in range(1, 9))}</div>
          </div>
        </div>
      </div>
    </div>

    <div class="trio-panel trio-panel-acc">
      <div class="trio-ptitle">RYTHMES &amp; ACCORDS <span class="trio-pnote">ACCORDS EN MODE RYTHMES &middot; SORTIE MIDI</span></div>
      <div class="trio-prow">{dropdown("style", "STYLE DE RYTHME", "trio-dd-wide")}{toggle("perc_midi", "MIDI PERCU")}{toggle("acc_on", "ACCORDS")}
      </div>
      <div class="trio-prow">{dropdown("key", "TONALITE", "trio-dd-3")}{dropdown("acc_style", "GRILLE", "trio-dd-3")}{dropdown("acc_voicing", "JEU", "trio-dd-3")}
      </div>
      <div class="trio-prow">{segmented("acc_color", "COULEUR DES ACCORDS", "trio-seg-color")}{knob("acc_hold", "TENUE", "s")}
      </div>
    </div>

    <div class="trio-feet">
      <div class="trio-fs trio-fs-l">
        <div class="trio-fsbtn" mod-role="input-control-port" mod-port-symbol="hit_l" mod-widget="switch"><i class="trio-fsring"></i></div>
        <div class="trio-fsname">FRAPPE</div>
        <div class="trio-fshold"></div>
      </div>
      <div class="trio-beats"></div>
      <div class="trio-fs trio-fs-r">
        <div class="trio-fsbtn" mod-role="input-control-port" mod-port-symbol="hit_r" mod-widget="switch"><i class="trio-fsring"></i></div>
        <div class="trio-fsname">SUIVANT</div>
        <div class="trio-fshold"></div>
      </div>
    </div>

  </div>

  <div class="mod-pedal-input trio-in">
    {{{{#effect.ports.audio.input}}}}
    <div class="mod-input mod-input-disconnected" title="{{{{name}}}}" mod-role="input-audio-port" mod-port-symbol="{{{{symbol}}}}">
      <div class="mod-pedal-input-image"></div>
    </div>
    {{{{/effect.ports.audio.input}}}}
    {{{{#effect.ports.midi.input}}}}
    <div class="mod-input mod-input-disconnected" title="{{{{name}}}}" mod-role="input-midi-port" mod-port-symbol="{{{{symbol}}}}">
      <div class="mod-pedal-input-image"></div>
    </div>
    {{{{/effect.ports.midi.input}}}}
    {{{{#effect.ports.cv.input}}}}
    <div class="mod-input mod-input-disconnected" title="{{{{name}}}}" mod-role="input-cv-port" mod-port-symbol="{{{{symbol}}}}">
      <div class="mod-pedal-input-image"></div>
    </div>
    {{{{/effect.ports.cv.input}}}}
  </div>

  <div class="mod-pedal-output trio-out">
    {{{{#effect.ports.audio.output}}}}
    <div class="mod-output mod-output-disconnected" title="{{{{name}}}}" mod-role="output-audio-port" mod-port-symbol="{{{{symbol}}}}">
      <div class="mod-pedal-output-image"></div>
    </div>
    {{{{/effect.ports.audio.output}}}}
    {{{{#effect.ports.midi.output}}}}
    <div class="mod-output mod-output-disconnected" title="{{{{name}}}}" mod-role="output-midi-port" mod-port-symbol="{{{{symbol}}}}">
      <div class="mod-pedal-output-image"></div>
    </div>
    {{{{/effect.ports.midi.output}}}}
  </div>

</div>
'''
open("modgui/icon-trio.html", "w").write(html)

outs = [l.strip() for l in open("gui_outputs.txt") if l.strip()]
mon = " ,\n            ".join('[ lv2:symbol "%s" ]' % s for s in outs)
mg = f'''@prefix lv2:    <http://lv2plug.in/ns/lv2core#> .
@prefix modgui: <http://moddevices.com/ns/modgui#> .

<http://moddevices.com/plugins/remy/trio-ecran>
    modgui:gui [
        modgui:resourcesDirectory <modgui> ;
        modgui:iconTemplate <modgui/icon-trio.html> ;
        modgui:stylesheet <modgui/style-trio.css> ;
        modgui:javascript <modgui/script-trio.js> ;
        modgui:settingsTemplate <modgui/settings-trio.html> ;
        modgui:screenshot <modgui/screenshot.png> ;
        modgui:thumbnail <modgui/thumbnail.png> ;
        modgui:brand "Remy" ;
        modgui:label "TRIO ECRAN" ;
        modgui:model "Trio Ecran" ;
        modgui:panel "trio" ;
        modgui:color "#ffb547" ;
        modgui:knob "trio" ;
        modgui:monitoredOutputs
            {mon}
    ] .
'''
open("modgui.ttl", "w").write(mg)
print("gabarit et modgui.ttl ecrits (%d sorties surveillees)" % len(outs))

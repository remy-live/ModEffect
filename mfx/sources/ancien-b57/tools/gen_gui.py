#!/usr/bin/env python3
"""Generate the MFX modgui (settings panel + pedal icon + stylesheet) from an
explicit port list, then check every symbol against the descriptor.
Rules applied come from modgui-essais / contraintes (measured on the Dwarf):
 - settings: MOD chrome verbatim, cells at NATIVE size (never resized), sections
   in flex-wrap with gap 0, .x-cell {float:none !important; position:relative}
 - icon: every element carries a FIXED class next to the {{{cns}}} one, and the
   stylesheet is written against the fixed classes only
 - drag-handle declared exactly like x42 tuna (no geometry of our own)
 - jacks: only `top` is set, never left/right
 - knobs: pure CSS, mod-widget="film" + mod-widget-rotation="270" (the element
   itself rotates), value shown by mod-role="input-control-value"
 - switches: mod-widget="switch" (classes on/off), selects: real <select>
"""
import re, sys, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ACOUSTIC = os.environ.get('MFX_FLAVOR') == 'acoustic'
BUNDLE = 'mfx-acoustic.lv2' if ACOUSTIC else 'mfx.lv2'
TTLNAME = 'mfx-acoustic.ttl' if ACOUSTIC else 'mfx.ttl'
TTL = open(os.path.join(ROOT, BUNDLE, TTLNAME)).read()

# --- ports actually declared (symbol -> dict) -------------------------------
ports = {}
# A port block runs from "[ a lv2:...Port" to the "]" that closes IT — not to
# the first "]" met, which for an enumerated port is the end of its first
# scalePoint (that truncation is what left the lists with a single entry in
# BUILD9). Walk the brackets.
def port_blocks(ttl):
    out, i = [], 0
    while True:
        m = re.compile(r'\[\s*a lv2:(?:ControlPort|AudioPort)').search(ttl, i)
        if not m: return out
        depth, j = 0, m.start()
        while j < len(ttl):
            if ttl[j] == '[': depth += 1
            elif ttl[j] == ']':
                depth -= 1
                if depth == 0: break
            j += 1
        out.append(ttl[m.start():j + 1]); i = j + 1
raw_blocks = {re.search(r'lv2:symbol "([^"]+)"', b).group(1): b for b in port_blocks(TTL)}
for blk in port_blocks(TTL):
    sym = re.search(r'lv2:symbol "([^"]+)"', blk).group(1)
    d = {'output': 'lv2:OutputPort' in blk,
         'toggled': 'lv2:toggled' in blk, 'integer': 'lv2:integer' in blk,
         'enum': 'lv2:enumeration' in blk, 'comment': '',
         'min': None, 'max': None, 'scale': []}
    m = re.search(r'rdfs:comment "([^"]*)"', blk); d['comment'] = m.group(1) if m else ''
    m = re.search(r'lv2:minimum (-?[\d.]+)', blk); d['min'] = float(m.group(1)) if m else None
    m = re.search(r'lv2:maximum (-?[\d.]+)', blk); d['max'] = float(m.group(1)) if m else None
    d['scale'] = re.findall(r'rdfs:label "([^"]+)" ; rdf:value (-?[\d.]+)', blk)
    ports[sym] = d

# --- layout: one section per effect, CYCLE order (what the foot sees) -------
# colour = the LED colour of the effect on the Dwarf
SECTIONS = [
    ("PEDAL", "#9aa4b1", [("nav","NAV"),("validate","VALIDATE"),("select","SELECT"),
                            ("hold","HOLD"),("xfade","CROSSFADE"),("gate","GATE"),("pair_mode","PAIR"),("tuner_ref","TUNER A"),("cpu_show","SHOW CPU"),("screen_nav","SCREEN NAV"),("tap","TAP"),("scene","SCENE"),("loop_cut","LOOPER"),("follow_drive","DRIVE"),("follow_fuzz","FUZZ"),("follow_chorus","CHORUS"),("follow_delay","DELAY"),("follow_solo","SOLO"),("follow_trem","TREM"),("follow_octave","OCTAVE"),("follow_amp","AMP"),("follow_reverb","REVERB"),
                            ("enc1","ENCODER 1"),("enc2","ENCODER 2"),("enc3","ENCODER 3"),
                            ("enc4","ENCODER 4"),("enc5","ENCODER 5"),("enc6","ENCODER 6")]),
    ("DRIVE",    "#e0433d", [("drive_on","ON"),("chain_on_drive","CHAIN"),("drive_menu","SOUND"),("drive_gate_db","GATE"),("drive_type","TYPE"),("drive","DRIVE"),
                            ("drive_tone","TONE"),("drive_level","LEVEL")]),
    ("FUZZ",     "#e8c832", [("fuzz_on","ON"),("chain_on_fuzz","CHAIN"),("fuzz_menu","SOUND"),("fuzz_gate_db","GATE"),("fuzz","FUZZ"),("fuzz_tone","TONE"),("fuzz_level","LEVEL")]),
    ("CHORUS",   "#3fc6d8", [("chorus_on","ON"),("chain_on_chorus","CHAIN"),("chorus_menu","SOUND"),("chorus_rate","RATE"),("chorus_depth","DEPTH"),("chorus_mix","MIX"),("chorus_level","LEVEL")]),
    ("DELAY",    "#4fcf62", [("delay_on","ON"),("chain_on_delay","CHAIN"),("delay_menu","SOUND"),("delay_time","TEMPO"),("delay_div","DIV"),
                            ("delay_feedback","FEEDBACK"),("delay_mix","MIX"),("delay_tail","TAIL"),("delay_tone","TONE"),("delay_wow","WOW"),("delay_level","LEVEL")]),
    ("SOLO",     "#d84fd0", [("solo_on","ON"),("chain_on_solo","CHAIN"),("solo_menu","SOUND"),("solo_sustain","SUSTAIN"),("solo_body","BODY"),("solo_level","LEVEL")]),
    ("TREMOLO",  "#f0f0f0", [("trem_on","ON"),("chain_on_trem","CHAIN"),("trem_menu","SOUND"),("trem_depth","DEPTH"),("trem_shape","SHAPE"),("trem_div","DIV"),("trem_level","LEVEL")]),
    ("AMP",    "#e88c3a", [("amp_on","ON"),("chain_on_amp","CHAIN"),("amp_voice","MODEL"),("amp_cab","CAB"),("amp_gain","GAIN"),
                            ("amp_bass","BASS"),("amp_mid","MID"),("amp_treble","TREBLE"),
                            ("amp_presence","PRESENCE"),("amp_level","LEVEL"),("amp_master","MASTER"),("amp_bright","BRIGHT"),("amp_gate_db","GATE")]),
    ("REVERB",   "#3fc6d8", [("reverb_on","ON"),("chain_on_reverb","CHAIN"),("reverb_menu","SOUND"),("reverb_decay","DECAY"),
                            ("reverb_mix","MIX"),("reverb_level","LEVEL"),("reverb_tone","TONE"),("reverb_damping","DAMPING"),
                            ("reverb_shimmer","SHIMMER"),("reverb_ratio","RATIO")]),
    ("OCTAVE",   "#5b8cff", [("octave_on","ON"),("chain_on_octave","CHAIN"),("octave_menu","SOUND"),("octave_mix","MIX"),("octave_tone","TONE"),("octave_split","SPLIT"),("octave_voice","VOICE"),("octave_pad","PAD"),("octave_volume","VOLUME")]),
]
SCREEN = os.environ.get('MFX_SCREEN') == '1'
SCREEN_HIDDEN = {"select", "pair_mode", "enc4", "enc5", "enc6"}
if SCREEN:
    # the screen editions: two switches and three encoders, nothing else to assign
    SECTIONS[0] = ("PEDAL", SECTIONS[0][1], [("nav","SWITCH 1"),("validate","SWITCH 2"),
                   ("enc1","ENCODER 1"),("enc2","ENCODER 2"),("enc3","ENCODER 3"),("page2","PAGE 2"),
                   ("screen_nav","SCREEN NAV"),("tap","TAP"),("scene","SCENE"),("hold","HOLD"),("xfade","CROSSFADE"),("gate","GATE"),("tuner_ref","TUNER A"),("cpu_show","SHOW CPU"),("loop_cut","LOOPER"),("follow_drive","DRIVE"),("follow_fuzz","FUZZ"),("follow_chorus","CHORUS"),("follow_delay","DELAY"),("follow_solo","SOLO"),("follow_trem","TREM"),("follow_octave","OCTAVE"),("follow_amp","AMP"),("follow_reverb","REVERB")])
if ACOUSTIC:
    _drop = {"follow_fuzz", "amp_bass", "amp_treble", "amp_presence", "amp_bright", "amp_cab"}
    _rename = {"SOLO": "COMP", "AMP": "PREAMP"}
    SECTIONS = [(_rename.get(n, n), col, [it for it in items if it[0] not in _drop])
                for n, col, items in SECTIONS if n != "FUZZ"]

# --- settings panel ---------------------------------------------------------
def cell(sym, label):
    p = ports[sym]
    t = p['comment'].replace('"', '&quot;')
    if p['enum']:
        opts = ''.join(f'<div mod-role="enumeration-option" mod-port-value="{v}">{l}</div>' for l, v in p['scale'])
        return (f'<div class="x-cell mod-enumerated" title="{t}"><span class="mod-enumerated-title">{label}</span>'
                f'<div class="mod-address" mod-role="input-control-address" mod-port-symbol="{sym}"></div>'
                f'<div class="mod-enumerated-list" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="custom-select">{opts}</div></div>')
    if p['toggled']:
        return (f'<div class="x-cell mod-switch" title="{t}"><span class="mod-switch-title">{label}</span>'
                f'<div class="mod-switch-image" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="film"></div>'
                f'<div class="mod-address" mod-role="input-control-address" mod-port-symbol="{sym}"></div></div>')
    steps = f' mod-knob-image-steps-{int(p["max"] - p["min"] + 1)}' if p['integer'] else ''
    return (f'<div class="x-cell mod-knob" title="{t}"><span class="mod-knob-title">{label}</span>'
            f'<span class="mod-knob-min-value" mod-role="input-control-minimum" mod-port-symbol="{sym}"></span>'
            f'<span class="mod-knob-max-value" mod-role="input-control-maximum" mod-port-symbol="{sym}"></span>'
            f'<span class="mod-knob-current-value" mod-role="input-control-value" mod-port-symbol="{sym}"></span>'
            f'<div class="mod-knob-image{steps}" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="film"></div>'
            f'<div class="mod-address" mod-role="input-control-address" mod-port-symbol="{sym}"></div></div>')

CHROME = open(os.path.join(ROOT, 'tools/chrome.html')).read()   # MOD's own header/bypass/presets, verbatim
settings_css = """<style>
.mod-pedal-settings .x-sec { margin: 6px 4px 10px 4px; }
.mod-pedal-settings .x-sec-title { font-family: "Ek Mukta",Helvetica,Arial,sans-serif; font-weight: bold;
  font-size: 15px; letter-spacing: 2px; padding: 4px 10px; margin: 0 0 4px 0; color: #eee;
  border-left: 6px solid var(--x-col); background: linear-gradient(90deg, rgba(255,255,255,.08), transparent); }
.mod-pedal-settings .x-sec-title span { color: var(--x-col); }
.mod-pedal-settings .x-sec-grid { display: flex; flex-wrap: wrap; align-items: flex-start; gap: 0;
  border-left: 6px solid var(--x-col); padding-left: 4px; }
.mod-pedal-settings .x-cell { float: none !important; position: relative; }
.mod-pedal-settings .x-break { flex: 0 0 100%; height: 0; }
</style>"""
secs = []
for name, col, items in SECTIONS:
    cells = ''.join(cell(s, l) for s, l in items)
    secs.append(f'<div class="x-sec" style="--x-col:{col}"><div class="x-sec-title"><span>&#9632;</span> {name}</div>'
                f'<div class="x-sec-grid">{cells}</div></div>')
settings = CHROME.replace('<!-- SECTIONS -->', settings_css + '\n' + '\n'.join(secs))
open(os.path.join(ROOT, BUNDLE, 'modgui/settings.html'), 'w').write(settings)

# --- pedal icon ---------------------------------------------------------------
def knob(sym, label):
    return (f'<div class="{{{{{{cns}}}}}}-ctl mfx-ctl"><div class="mfx-lab">{label}</div>'
            f'<div class="mfx-ring"><div class="mfx-knob" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="film" mod-widget-rotation="270">'
            f'<div class="mfx-cap"></div><div class="mfx-ptr"></div></div></div>'
            f'<div class="mfx-val" mod-role="input-control-value" mod-port-symbol="{sym}"></div></div>')
def sw(sym):
    return (f'<div class="mfx-sw" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="switch"><div class="mfx-led"></div></div>')
def sel(sym, label):
    p = ports[sym]
    opts = ''.join(f'<option value="{v}">{l}</option>' for l, v in p['scale'])
    return (f'<div class="{{{{{{cns}}}}}}-ctl mfx-ctl mfx-ctl-sel"><div class="mfx-lab">{label}</div>'
            f'<select class="mfx-sel" mod-role="input-control-port" mod-port-symbol="{sym}" mod-widget="select">{opts}</select></div>')

# ------------------------------------------------------------------ the pedal
# BUILD45: a pedalboard. Nine pedals on a board, in the order the sound takes,
# left to right, the amp head in the middle. Each pedal: its three page-1
# controls, its name, a footswitch (ON, its LED follows the switch) and a small
# CHAIN switch. Only page 1 lives here; everything else is in the panel.
PEDALS = [  # name, colour, dark text?, on switch, chain switch, controls
    ("OCTAVE",  "#5b8cff", False, "octave_on", "chain_on_octave", [("octave_mix","MIX"),("octave_tone","TONE"),("octave_split","SPLIT")]),
    ("FUZZ",    "#e8c832", True,  "fuzz_on",   "chain_on_fuzz",   [("fuzz","FUZZ"),("fuzz_tone","TONE"),("fuzz_level","LEVEL")]),
    ("DRIVE",   "#e0433d", False, "drive_on",  "chain_on_drive",  [("drive","DRIVE"),("drive_tone","TONE"),("drive_level","LEVEL")]),
    ("SOLO",    "#d84fd0", False, "solo_on",   "chain_on_solo",   [("solo_sustain","SUST"),("solo_body","BODY"),("solo_level","LEVEL")]),
    "AMP",
    ("CHORUS",  "#3fc6d8", True,  "chorus_on", "chain_on_chorus", [("chorus_rate","RATE"),("chorus_depth","DEPTH"),("chorus_mix","MIX")]),
    ("TREMOLO", "#e9e9e9", True,  "trem_on",   "chain_on_trem",   [("trem_depth","DEPTH"),("trem_shape","SHAPE")]),
    ("DELAY",   "#4fcf62", True,  "delay_on",  "chain_on_delay",  [("delay_time","TIME"),("delay_feedback","FDBK"),("delay_mix","MIX")]),
    ("REVERB",  "#7fd4e0", True,  "reverb_on", "chain_on_reverb", [("reverb_decay","DECAY"),("reverb_mix","MIX"),("reverb_level","LEVEL")]),
]
if ACOUSTIC:
    PEDALS = [
        "AMP",
        ("COMP",    "#c9a36b", True,  "solo_on",   "chain_on_solo",   [("solo_sustain","SUST"),("solo_body","BODY"),("solo_level","LEVEL")]),
        ("DRIVE",   "#c2573a", False, "drive_on",  "chain_on_drive",  [("drive","DRIVE"),("drive_tone","TONE"),("drive_level","LEVEL")]),
        ("OCTAVE",  "#5b7fb0", False, "octave_on", "chain_on_octave", [("octave_mix","MIX"),("octave_tone","TONE"),("octave_split","SPLIT")]),
        ("CHORUS",  "#6fb3a6", True,  "chorus_on", "chain_on_chorus", [("chorus_rate","RATE"),("chorus_depth","DEPTH"),("chorus_mix","MIX")]),
        ("TREMOLO", "#e8dcc4", True,  "trem_on",   "chain_on_trem",   [("trem_depth","DEPTH"),("trem_shape","SHAPE")]),
        ("DELAY",   "#8fae5a", True,  "delay_on",  "chain_on_delay",  [("delay_time","TIME"),("delay_feedback","FDBK"),("delay_mix","MIX")]),
        ("REVERB",  "#9cc3c9", True,  "reverb_on", "chain_on_reverb", [("reverb_decay","DECAY"),("reverb_mix","MIX"),("reverb_level","LEVEL")]),
    ]
def pedal(p):
    name, col, darktext, on, ch, items = p
    extra = sel("trem_div", "DIV") if name == "TREMOLO" else ""
    return (f'<div class="{{{{{{cns}}}}}}-ped mfx-ped{" mfx-ink" if darktext else ""}" style="--x-col:{col}">'
            f'<div class="mfx-pknobs">{"".join(knob(s, l) for s, l in items)}</div>'
            f'<div class="mfx-pextra">{extra}</div>'
            f'<div class="mfx-pchain"><div class="mfx-chlab">CHAIN</div>{sw(ch)}</div>'
            f'<div class="mfx-pname">{name}</div>'
            f'<div class="mfx-pfoot">{sw(on)}</div></div>')
def amp_head():
    if ACOUSTIC:
        knobs = knob("amp_gain","DEPTH") + knob("amp_mid","FREQ") + knob("amp_master","LEVEL")
        name = "PREAMP"
    else:
        knobs = knob("amp_gain","GAIN") + knob("amp_master","MASTER") + knob("amp_mid","MID")
        name = "AMP"
    return (f'<div class="{{{{{{cns}}}}}}-head mfx-head" style="--x-col:#e88c3a">'
            f'<div class="mfx-grille"></div>'
            f'<div class="mfx-plate"><div class="mfx-prow"><div class="mfx-alogo">{name}</div>{sel("amp_voice","MODEL")}'
            f'<div class="mfx-pchain"><div class="mfx-chlab">CHAIN</div>{sw("chain_on_amp")}</div></div>'
            f'<div class="mfx-prow">{knobs}'
            f'<div class="mfx-aon">{sw("amp_on")}</div></div></div></div>')
LOGO = 'MFX ACOUSTIC' if ACOUSTIC else 'MFX'
BUILDLBL = 'MFXA_BUILD12' if ACOUSTIC else 'MFX_BUILD57'
board = "".join(amp_head() if p == "AMP" else pedal(p) for p in PEDALS)
icon = f'''<div class="mod-pedal {{{{{{cns}}}}}}-pedal mfx-pedal">
    <div mod-role="drag-handle" class="mod-drag-handle"></div>
    <div class="{{{{{{cns}}}}}}-face mfx-face">
        <div class="mfx-rail"><div class="mfx-logo">{LOGO}</div><div class="mfx-motto">SIGNAL FLOWS LEFT TO RIGHT</div>
            <div class="mod-light on mfx-light" mod-role="bypass-light"></div><div class="mfx-build">{BUILDLBL}</div></div>
        <div class="mfx-board">{board}
            <div class="mfx-byp"><div class="mfx-bylab">BYPASS</div><div class="mod-footswitch mfx-fs" mod-role="bypass"></div></div>
        </div>
    </div>
    <div class="mod-pedal-input">
        {{{{#effect.ports.audio.input}}}}
        <div class="mod-input mod-input-disconnected" title="{{{{name}}}}" mod-role="input-audio-port" mod-port-symbol="{{{{symbol}}}}"><div class="mod-pedal-input-image"></div></div>
        {{{{/effect.ports.audio.input}}}}
    </div>
    <div class="mod-pedal-output">
        {{{{#effect.ports.audio.output}}}}
        <div class="mod-output mod-output-disconnected" title="{{{{name}}}}" mod-role="output-audio-port" mod-port-symbol="{{{{symbol}}}}"><div class="mod-pedal-output-image"></div></div>
        {{{{/effect.ports.audio.output}}}}
    </div>
</div>
'''
open(os.path.join(ROOT, BUNDLE, 'modgui/icon.html'), 'w').write(icon)

W, H = (1210 if ACOUSTIC else 1300), 250
BOARD_BG = ('repeating-linear-gradient(92deg,#6b4a2b 0 7px,#5e4024 7px 13px,#74512f 13px 19px)' if ACOUSTIC
            else 'repeating-linear-gradient(90deg,#1b1c20 0 3px,#202126 3px 6px)')
css = f'''/* MFX modgui — a pedalboard. FIXED classes only; jacks are direct children of
   .mod-pedal above the face; the face lets the mouse through, controls catch it. */
.mod-pedal.mfx-pedal {{ position:absolute; width:{W}px; height:{H}px; border-radius:14px;
  background:{BOARD_BG};
  box-shadow:inset 0 0 0 2px #0b0c0e, 0 14px 30px rgba(0,0,0,.6);
  font-family:"Ek Mukta",Helvetica,Arial,sans-serif; color:#ddd; }}
.mfx-face {{ position:absolute; left:0; top:0; right:0; bottom:0; pointer-events:none; z-index:2; }}
/* mod-ui lays its invisible drag handle over the WHOLE pedal at z-index 20:
   left there, it eats every click. Under the face, it still catches the
   clicks that fall between controls, so the pedal can still be dragged. */
.mod-pedal.mfx-pedal .mod-drag-handle {{ z-index:1; }}
.mfx-face .mfx-knob, .mfx-face .mfx-sw, .mfx-face .mfx-sel, .mfx-face .mfx-fs {{ pointer-events:auto; }}
.mfx-rail {{ position:absolute; left:18px; right:18px; top:10px; height:22px; border-radius:4px;
  background:linear-gradient(#5a5e66,#2b2d32); display:flex; align-items:center; gap:14px; padding:0 12px; }}
.mfx-logo {{ font-size:14px; font-weight:800; letter-spacing:6px; color:#f5f5f5; }}
.mfx-motto {{ font-size:8px; letter-spacing:3px; color:#c9ccd2; }}
.mfx-light {{ position:relative; margin-left:auto; width:16px; height:16px; }}
.mfx-build {{ font-size:8px; letter-spacing:1px; color:#9aa0aa; }}
.mfx-board {{ position:absolute; left:26px; right:26px; top:44px; height:186px; display:flex; align-items:flex-end; gap:14px; }}
.mfx-ped {{ position:relative; flex:0 0 112px; height:180px; border-radius:12px; color:#f2f2f2;
  background:linear-gradient(180deg,var(--x-col),var(--x-col) 45%,rgba(0,0,0,.25)), var(--x-col);
  box-shadow:inset 0 2px 0 rgba(255,255,255,.35), inset 0 -4px 0 rgba(0,0,0,.35), 0 8px 14px rgba(0,0,0,.6); }}
.mfx-ped.mfx-ink {{ color:#17181b; }}
.mfx-pknobs {{ display:flex; justify-content:space-around; padding:8px 4px 0; }}
.mfx-pextra {{ height:20px; display:flex; justify-content:center; }}
.mfx-pchain {{ position:absolute; right:7px; top:88px; display:flex; align-items:center; gap:4px; }}
.mfx-chlab {{ font-size:6.5px; letter-spacing:1px; opacity:.75; }}
.mfx-pname {{ position:absolute; left:0; right:0; top:106px; text-align:center; font-size:12px; font-weight:800; letter-spacing:2px; }}
.mfx-pfoot {{ position:absolute; left:50%; bottom:12px; margin-left:-20px; width:40px; height:40px; }}
.mfx-ctl {{ width:34px; text-align:center; }}
.mfx-lab {{ font-size:7px; letter-spacing:1px; height:9px; line-height:9px; text-align:center; opacity:.85; }}
.mfx-ring {{ position:relative; width:30px; height:30px; margin:1px auto 0; }}
.mfx-knob {{ position:absolute; left:2px; top:2px; width:26px; height:26px; border-radius:50%; cursor:pointer;
  background:radial-gradient(circle at 35% 30%,#6d727c,#26292f 65%,#121316);
  box-shadow:0 2px 4px rgba(0,0,0,.75), 0 0 0 1.5px #0d0e10; }}
.mfx-cap {{ position:absolute; left:7px; top:7px; width:12px; height:12px; border-radius:50%; background:#1a1c20; }}
.mfx-ptr {{ position:absolute; left:50%; top:2px; width:2.5px; height:8px; margin-left:-1.25px; border-radius:2px; background:#fff; }}
.mfx-val {{ font-size:7.5px; height:10px; line-height:10px; text-align:center; opacity:.9; }}
.mfx-ctl-sel {{ width:auto; }}
.mfx-sel {{ width:72px; font-size:8px; background:rgba(0,0,0,.55); color:#f0f0f0; border:1px solid rgba(0,0,0,.6); border-radius:3px; padding:1px 0; }}
.mfx-sw {{ position:relative; width:18px; height:10px; border-radius:5px; cursor:pointer; background:rgba(0,0,0,.4); }}
.mfx-led {{ position:absolute; right:1px; top:1px; width:8px; height:8px; border-radius:50%; background:#8c8f96; }}
.mfx-sw.on .mfx-led {{ background:#f2f2f2; box-shadow:0 0 6px #fff; }}
.mfx-pfoot .mfx-sw, .mfx-aon .mfx-sw {{ width:40px; height:40px; border-radius:0;
  background-color:transparent; background-image:url(/resources/pedals/footswitch.png); background-repeat:no-repeat;
  background-position:bottom center; background-size:auto 80px; filter:drop-shadow(0 3px 4px rgba(0,0,0,.7)); }}
.mfx-pfoot .mfx-sw.on, .mfx-aon .mfx-sw.on {{ background-position:top center; }}
.mfx-pfoot .mfx-led, .mfx-aon .mfx-led {{ left:15px; right:auto; top:-28px; width:10px; height:10px; background:#3a0a0a; box-shadow:inset 0 0 0 1px #000; }}
.mfx-pfoot .mfx-sw.on .mfx-led, .mfx-aon .mfx-sw.on .mfx-led {{ background:#ff3b30; box-shadow:0 0 10px #ff3b30; }}
.mfx-head {{ position:relative; flex:0 0 190px; height:180px; border-radius:10px; padding:8px; box-sizing:border-box; color:#2a2119;
  background:repeating-linear-gradient(45deg,#1d1a17 0 2px,#15120f 2px 4px); box-shadow:inset 0 0 0 3px #3a2c1f, 0 8px 14px rgba(0,0,0,.6); }}
.mfx-grille {{ height:46px; border-radius:5px; background:repeating-linear-gradient(135deg,#6b5a45 0 2px,#4a3f31 2px 4px); box-shadow:inset 0 0 0 2px #2a2119; }}
.mfx-plate {{ margin-top:6px; height:112px; border-radius:5px; background:linear-gradient(#e7d3b0,#c9ae82); padding:4px 6px; box-sizing:border-box; }}
.mfx-prow {{ position:relative; display:flex; align-items:center; justify-content:space-between; gap:4px; min-height:26px; }}
.mfx-alogo {{ font-size:11px; font-weight:800; letter-spacing:2px; }}
.mfx-plate .mfx-pchain {{ position:static; }}
.mfx-plate .mfx-sel {{ width:70px; background:#2a2119; color:#f3d9b5; }}
.mfx-aon {{ position:relative; width:40px; height:40px; margin-top:10px; }}
.mfx-aon .mfx-led {{ top:-12px; left:-12px; }}
.mfx-byp {{ flex:0 0 60px; height:180px; position:relative; display:flex; flex-direction:column; align-items:center; justify-content:flex-end; }}
.mfx-bylab {{ font-size:7px; letter-spacing:2px; color:#9aa0aa; margin-bottom:6px; }}
.mfx-fs {{ position:relative; width:48px; height:48px; margin-bottom:10px; cursor:pointer;
  background-image:url(/resources/pedals/footswitch.png); background-position:bottom center; background-repeat:no-repeat; background-size:auto 96px;
  filter:drop-shadow(0 3px 4px rgba(0,0,0,.7)); }}
.mfx-fs.on {{ background-position-y:top !important; }}
.mod-pedal.mfx-pedal .mod-pedal-input {{ top:{H//2 - 30}px; z-index:5; }}
.mod-pedal.mfx-pedal .mod-pedal-output {{ top:{H//2 - 30}px; z-index:5; }}
'''

open(os.path.join(ROOT, BUNDLE, 'modgui/style.css'), 'w').write(css)

# mod-ui loads every plugin's stylesheet into the SAME page, and our fixed
# classes are global: with both pedals installed, MFX Acoustic's rules (loaded
# later) repainted MFX in wood and shrank its board. Each pedal therefore owns
# its own class prefix: mfx- for MFX, mfxa- for MFX Acoustic.
if ACOUSTIC:
    for _f in ('icon.html', 'settings.html', 'style.css'):
        _p = os.path.join(ROOT, BUNDLE, 'modgui', _f)
        _s = open(_p).read()
        _s = re.sub(r'(?<![A-Za-z0-9_])mfx-', 'mfxa-', _s)
        open(_p, 'w').write(_s)
        if _f == 'style.css': css = _s            # the checks below read these too
        elif _f == 'icon.html': icon = _s

# --- checks -----------------------------------------------------------------
fail = 0
inputs = {s for s, p in ports.items() if not p['output'] and s not in ('in', 'out')}
for fname in ('settings.html', 'icon.html'):
    html = open(os.path.join(ROOT, BUNDLE, 'modgui', fname)).read()
    for s in re.findall(r'mod-port-symbol="([^"{}]+)"', html):
        if s not in ports: print(fname, 'unknown symbol', s); fail += 1
    used = set(re.findall(r'mod-port-symbol="([^"{}]+)"', html))
    if fname == 'settings.html':
        missing = {s for s in inputs - used if 'notOnGUI' not in raw_blocks.get(s, '') and not (SCREEN and s in SCREEN_HIDDEN) and not (not SCREEN and s == 'page2')}   # hidden on purpose
        if missing: print('settings.html misses', sorted(missing)); fail += 1
# every enumerated cell must carry ALL the declared entries (BUILD9 wrote one)
settings_html = open(os.path.join(ROOT, BUNDLE, 'modgui/settings.html')).read()
raw_blocks = {re.search(r'lv2:symbol "([^"]+)"', b).group(1): b for b in port_blocks(TTL)}
for sym, p in ports.items():
    if not p['enum']: continue
    if 'notOnGUI' in raw_blocks[sym]: continue          # kept in the descriptor, hidden on purpose
    declared = len(re.findall(r'rdf:value', raw_blocks[sym]))
    key = 'mod-port-symbol="%s" mod-widget="custom-select"' % sym
    if key not in settings_html: print('settings.html: no list for', sym); fail += 1; continue
    seg = settings_html[settings_html.index(key):]
    seg = seg[:seg.index('</div></div></div>')]
    written = len(re.findall(r'mod-port-value=', seg))
    if written != declared or written < 2:
        print('settings.html: %s has %d options written, %d declared' % (sym, written, declared)); fail += 1
icon_html = open(os.path.join(ROOT, BUNDLE, 'modgui/icon.html')).read()
classes = set(re.findall(r'class="([^"]+)"', icon_html))
classes = {c for cl in classes for c in cl.split()}
for sel_ in re.findall(r'\.((?:mfx|mod)-[a-z0-9-]+)', css):
    if sel_ not in classes and sel_ not in ('mod-pedal-input', 'mod-pedal-output'):
        print('style.css selector not in icon:', sel_); fail += 1
# the whammy lessons, as checks
root = icon_html[icon_html.index('<div class="mod-pedal'):]
for jack in ('mod-pedal-input', 'mod-pedal-output'):
    pos = root.index('<div class="%s">' % jack)
    depth = root[:pos].count('<div') - root[:pos].count('</div')
    if depth != 1: print('%s is not a direct child of .mod-pedal (depth %d)' % (jack, depth)); fail += 1
    if not re.search(r'\.mod-pedal\.mfxa?-pedal \.%s \{[^}]*z-index' % jack, css): print('%s has no z-index' % jack); fail += 1
if 'pointer-events:none' not in css.replace(' ', ''): print('face is not transparent to the mouse'); fail += 1
for need in ('mod-role="input-audio-port"', 'mod-role="output-audio-port"', 'mod-pedal-input-image', 'mod-pedal-output-image'):
    if need not in icon_html: print('jack markup misses', need); fail += 1
# mod-ui's drag handle covers the whole pedal at z-index 20: without this rule
# nothing on the pedal can be clicked (lost once, BUILD45)
_css = open(os.path.join(ROOT, BUNDLE, 'modgui/style.css')).read()
if not re.search(r'\.mod-drag-handle \{[^}]*z-index:1', _css): print('drag handle not lowered under the face'); fail += 1
_mine, _other = ('mfxa-', 'mfx-') if ACOUSTIC else ('mfx-', 'mfxa-')
_classes = set(re.findall(r'\.([A-Za-z][A-Za-z0-9_-]*)', _css))
_stray = sorted(c for c in _classes if c.startswith(_other) and not c.startswith(_mine))
if _stray: print('classes shared with the other pedal:', _stray[:5]); fail += 1
# mod-ui binds control INPUTS only: an output in a cell renders as
# "No such symbol". Measured on BUILD18 with cpu_us.
for _name, _p in ports.items():
    if _p['output'] and ('mod-port-symbol="%s"' % _name) in settings_html:
        print('settings.html: %s is an OUTPUT port, mod-ui cannot bind it' % _name); fail += 1

# a plugin with no preview shows up blank in mod-ui's browser
mg = open(os.path.join(ROOT, BUNDLE, 'modgui.ttl')).read()
for kind, name, want in (('screenshot', 'screenshot.png', (320, 240)),
                         ('thumbnail', 'thumbnail.png', (128, 96))):
    path = os.path.join(ROOT, BUNDLE, 'modgui', name)
    if 'modgui:%s' % kind not in mg:
        print('modgui.ttl does not declare a %s' % kind); fail += 1
    elif not os.path.exists(path):
        print('%s is declared but missing' % name); fail += 1
    else:
        head = open(path, 'rb').read(24)
        got = (int.from_bytes(head[16:20], 'big'), int.from_bytes(head[20:24], 'big'))
        if got != want:
            print('%s is %dx%d, expected %dx%d' % (name, got[0], got[1], want[0], want[1])); fail += 1

print('gui:', 'FAIL' if fail else 'OK', '| height', H, '| panel cells', sum(len(i) for _, _, i in SECTIONS))
sys.exit(1 if fail else 0)

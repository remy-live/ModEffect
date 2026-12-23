#!/usr/bin/env python3
"""Build the voice-screen.lv2 bundle from the plain Voice bundle files.

Same binary source compiled with -DVOICE_SCREEN; this script only writes
the descriptor side: new URI, new names, the two fullscreen widgets, the
page-1/page-2 names on the ports a widget page uses, and the six click
ports appended at the end of each variant."""
import os, re, shutil, sys

SRC = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(SRC, "voice-screen.lv2")
OLD = "http://remy-live.github.io/lv2/voice"
NEW = "http://remy-live.github.io/lv2/voice-screen"

RENAME = {
    "nav": "P1 SWITCH 1", "validate": "P1 SWITCH 2",
    "fx_enc1": "P1 ENCODER 1", "fx_enc2": "P1 ENCODER 2", "fx_enc3": "P1 ENCODER 3",
    "next_user": "P2 SWITCH 1", "fav_browse": "P2 SWITCH 2",
    "enc_slot": "P2 ENCODER 1", "enc_param": "P2 ENCODER 2", "enc_value": "P2 ENCODER 3",
}
CLICKS = [
    ("p1_clk1", "P1 CLICK 1", "Encoder 1 click, page 1: nothing (kept for later)."),
    ("p1_clk2", "P1 CLICK 2", "Encoder 2 click, page 1: the pointed setting back to what the program says."),
    ("p1_clk3", "P1 CLICK 3", "Encoder 3 click, page 1: nothing (kept for later)."),
    ("p2_clk1", "P2 CLICK 1", "Encoder 1 click, page 2: nothing (kept for later)."),
    ("p2_clk2", "P2 CLICK 2", "Encoder 2 click, page 2: the pointed setting back to what the program says."),
    ("p2_clk3", "P2 CLICK 3", "Encoder 3 click, page 2: nothing (kept for later)."),
]

def click_ports(first_index):
    out = []
    for k, (sym, name, comment) in enumerate(CLICKS):
        out.append(f"""    ] , [
        a lv2:ControlPort , lv2:InputPort ;
        lv2:index {first_index + k} ;
        lv2:symbol "{sym}" ;
        lv2:name "{name}" ;
        lv2:portProperty lv2:toggled , lv2:integer ;
        lv2:default 0.0 ;
        lv2:minimum 0.0 ;
        lv2:maximum 1.0 ;
        rdfs:comment "{comment} A click on a Dwarf encoder sends 0 or 1 and stays there: any CHANGE is one click."
""")
    out.append(f"""    ] , [
        a lv2:ControlPort , lv2:InputPort ;
        lv2:index {first_index + len(CLICKS)} ;
        lv2:symbol "lock_foot" ;
        lv2:name "Locks on the pedal" ;
        lv2:portProperty lv2:toggled , lv2:integer ;
        lv2:default 0.0 ;
        lv2:minimum 0.0 ;
        lv2:maximum 1.0 ;
        rdfs:comment "Option. On: a LOCK line at the end of each effect (page 1) and of each block IN / DYN / EQ / OUT (page 2), and a padlock on the icon of what is locked. Off (default): the locks are set here, on the web page, only."
""")
    return "".join(out)

def convert_descriptor(text, stereo):
    t = text.replace(OLD, NEW)
    t = t.replace('doap:name "Voice Stereo" ;', 'doap:name "Voice Screen Stereo" ;')
    t = t.replace('doap:name "Voice" ;', 'doap:name "Voice Screen" ;')
    t = t.replace('mod:label "VOICE ST" ;', 'mod:label "VSCR ST" ;')
    t = t.replace('mod:label "VOICE" ;', 'mod:label "VOICE SCR" ;')
    t = t.replace("@prefix urid:   <http://lv2plug.in/ns/ext/urid#> .",
                  "@prefix urid:   <http://lv2plug.in/ns/ext/urid#> .\n@prefix ahw:    <https://github.com/sejerpz/alabs-hmi-widgets#> .")
    assert "@prefix ahw:" in t
    t = t.replace("        <http://kx.studio/ns/lv2ext/control-input-port-change-request> ;\n    lv2:extensionData hmi:PluginNotification , state:interface ,\n        work:interface ;",
                  "        <http://kx.studio/ns/lv2ext/control-input-port-change-request> , ahw:WidgetDraw ;\n"
                  "    lv2:extensionData hmi:PluginNotification , state:interface ,\n        work:interface , ahw:WidgetNotification ;\n"
                  "    ahw:widget [ a ahw:Widget ; lv2:symbol \"page1\" ; lv2:name \"VOICE EFFECTS\" ;\n"
                  "                 ahw:fullscreen true ; ahw:pixelFormat ahw:Mono1 ] ,\n"
                  "               [ a ahw:Widget ; lv2:symbol \"page2\" ; lv2:name \"VOICE SOUNDS\" ;\n"
                  "                 ahw:fullscreen true ; ahw:pixelFormat ahw:Mono1 ] ;")
    assert "ahw:WidgetNotification" in t and "page2" in t
    for sym, name in RENAME.items():
        pat = re.compile(r'(lv2:symbol "%s" ;\n\s*lv2:name ")[^"]*(")' % re.escape(sym))
        t, n = pat.subn(r'\g<1>%s\g<2>' % name, t)
        assert n == 1, sym
    t, n = re.subn(r'(lv2:symbol "gate" ;\n\s*lv2:name "GATE" ;\n\s*lv2:default -80\.0 ;\n\s*lv2:minimum -80\.0 ;\n\s*lv2:maximum )-20\.0',
                   r'\g<1>0.0', t)
    assert n == 1, "gate range"
    t = t.replace("At -80 dB the gate does nothing whatever its switch says.",
                  "At -80 dB the gate is OFF. Up to 0 dB here, for a hot microphone. On the screen, the GATE line shows the level now as a tick: in silence, set the threshold just above it.")
    last = max(int(m) for m in re.findall(r"lv2:index (\d+) ;", t))
    assert last == (123 if stereo else 121), last
    idx = t.rfind("    ] .")
    assert idx > 0
    t = t[:idx] + click_ports(last + 1) + "    ] .\n"
    return t

def main():
    if os.path.exists(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    for fn, stereo in (("voice.ttl", False), ("voice_stereo.ttl", True)):
        with open(os.path.join(SRC, fn)) as f:
            t = convert_descriptor(f.read(), stereo)
        with open(os.path.join(OUT, fn.replace("voice", "voice-screen")), "w") as f:
            f.write(t)
    for fn in ("manifest.ttl", "presets.ttl", "modgui.ttl"):
        with open(os.path.join(SRC, fn)) as f:
            t = f.read().replace(OLD, NEW)
        t = t.replace("<voice.so>", "<voice-screen.so>")
        t = t.replace("<voice.ttl>", "<voice-screen.ttl>").replace("<voice_stereo.ttl>", "<voice-screen_stereo.ttl>")
        t = t.replace('modgui:label "VOICE" ;', 'modgui:label "VOICE SCR" ;')
        with open(os.path.join(OUT, fn), "w") as f:
            f.write(t)
    shutil.copytree(os.path.join(SRC, "modgui"), os.path.join(OUT, "modgui"))
    # the bench of the port list: symbols in the descriptor, in order, against the C table
    with open(os.path.join(SRC, "voice.c")) as f:
        c = f.read()
    spec = c[c.index("static const CtlSpec ctl_spec[CTL_COUNT] = {"):]
    spec = spec[:spec.index("\n};")]
    c_syms = re.findall(r'\{ "([a-z0-9_]+)",', spec)
    with open(os.path.join(OUT, "voice-screen.ttl")) as f:
        t = f.read()
    ttl_syms = re.findall(r'lv2:symbol "([a-z0-9_]+)"', t)
    ttl_syms = [s for s in ttl_syms if s not in ("in", "out", "in_l", "in_r", "out_l", "out_r", "page1", "page2")]
    assert c_syms == ttl_syms, (len(c_syms), len(ttl_syms), [(a, b) for a, b in zip(c_syms, ttl_syms) if a != b][:5])
    print("bundle written:", OUT, "-", len(c_syms), "controls, symbols match the C table")

if __name__ == "__main__":
    main()

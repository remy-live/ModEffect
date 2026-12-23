from kit_ports import KIT, BLOCK
ALLS = [k[0] for k in KIT]          # BUILD34 : le kit de l'atelier, 16 sons
NS = len(ALLS)
STYLES = ["ROCK","BALLADE","BOSSA","FUNK","VALSE","CAJON","POP","HARD ROCK",
          "SLOW ROCK","SHUFFLE","DISCO","REGGAE","SAMBA","MARCHE","COUNTRY","FOLK",
          "SKA","TWIST","BOLERO","RUMBA","CHA CHA","TANGO","BLUES SHUFFLE","BOOM BAP"]
MODES  = ["PERCU","SEQUENCEUR","RYTHMES","FAVORIS"]

def sp(labels):
    return "\n".join('        lv2:scalePoint [ rdfs:label "%s" ; rdf:value %d ] ;' % (l, i)
                     for i, l in enumerate(labels))

P = []
# BUILD35 : groupes de ports (pg:group). mod-ui range ses reglages par groupe ;
# notre gabarit de reglages (settings-trio.html) passe a la ligne a chaque
# nouveau groupe : une ligne par percussion.
URI = "http://moddevices.com/plugins/remy/trio-ecran"   # BUILD36 : plugin a part, l ancien TRIO reste installe
GROUPS = []          # (symbole, nom)
GRP = [None]
def group(sym, name):
    GROUPS.append((sym, name)); GRP[0] = sym
def port(idx, sym, name, **kw):
    lines = ["    [", "        a lv2:ControlPort , lv2:InputPort ;",
             "        lv2:index %d ;" % idx,
             '        lv2:symbol "%s" ;' % sym,
             '        lv2:name "%s" ;' % name,]
    if kw.get("short"): lines.append('        lv2:shortName "%s" ;' % kw["short"])
    g = kw.get("g", GRP[0])
    if g: lines.append("        pg:group <%s#%s> ;" % (URI, g))
    lines += [
             "        lv2:default %s ;" % kw["d"],
             "        lv2:minimum %s ;" % kw["mn"],
             "        lv2:maximum %s ;" % kw["mx"]]
    if kw.get("props"): lines.append("        lv2:portProperty %s ;" % kw["props"])
    if kw.get("sp"): lines.append(kw["sp"])
    if kw.get("unit"): lines.append("        units:unit units:%s ;" % kw["unit"])
    lines.append("    ]")
    P.append("\n".join(lines))

P.append("""    [
        a lv2:AudioPort , lv2:InputPort ;
        lv2:index 0 ; lv2:symbol "in" ; lv2:name "In"
    ]""")
P.append("""    [
        a lv2:AudioPort , lv2:OutputPort ;
        lv2:index 1 ; lv2:symbol "out" ; lv2:name "Out"
    ]""")
group("grp_temps", "TEMPS ET SYNCHRO"); group("grp_kit", "KIT"); group("grp_acc", "ACCORDS")
GROUPS.insert(0, ("grp_jeu", "JEU")); GRP[0] = "grp_jeu"
port(2, "master", "Master", d="0.9", mn="0.0", mx="2.0")
port(3, "hit_l", "Switch gauche", d="0", mn="0", mx="1",
     props="lv2:toggled , mod:preferMomentaryOnByDefault")
port(4, "hit_r", "Switch droit", d="0", mn="0", mx="1",
     props="lv2:toggled , mod:preferMomentaryOnByDefault")
port(5, "mode", "Mode", d="0", mn="0", mx="3",
     props="lv2:integer , lv2:enumeration", sp=sp(MODES))
port(6, "tempo", "Tempo", d="100", mn="40", mx="200",
     props="lv2:integer", unit="bpm", g="grp_temps")
port(7, "snd_l", "Son gauche", d="0", mn="0", mx=str(NS - 1),
     props="lv2:integer , lv2:enumeration", sp=sp(ALLS))
port(8, "snd_r", "Son droit", d="3", mn="0", mx=str(NS - 1),
     props="lv2:integer , lv2:enumeration", sp=sp(ALLS))
port(9, "style", "Style", d="0", mn="0", mx="23",
     props="lv2:integer , lv2:enumeration", sp=sp(STYLES))
port(10, "bars", "Mesures", d="2", mn="1", mx="8", props="lv2:integer", g="grp_temps")
port(11, "metro_level", "Metronome", d="0.5", mn="0.0", mx="1.0", g="grp_temps")
idx = 12
port(idx, "sig_num", "Signature : temps", d="4", mn="2", mx="12", props="lv2:integer", g="grp_temps"); idx += 1
port(idx, "sig_den", "Signature : unite", d="4", mn="4", mx="8",
     props="lv2:integer , lv2:enumeration",
     sp='        lv2:scalePoint [ rdfs:label "4" ; rdf:value 4 ] ;\n        lv2:scalePoint [ rdfs:label "8" ; rdf:value 8 ] ;', g="grp_temps"); idx += 1
port(idx, "fav_slot", "Favori", d="1", mn="1", mx="8", props="lv2:integer"); idx += 1
port(idx, "sel_inst", "Kit : percussion", d="0", mn="0", mx=str(NS - 1),
     props="lv2:integer , lv2:enumeration", sp=sp(ALLS), g="grp_kit"); idx += 1
port(idx, "sel_on", "Kit : incluse", d="1", mn="0", mx="1", props="lv2:toggled", g="grp_kit"); idx += 1
port(idx, "sel_vol", "Kit : volume", d="0.85", mn="0.0", mx="1.0", g="grp_kit"); idx += 1
port(idx, "perc_midi", "Percussion en MIDI", d="0", mn="0", mx="1", props="lv2:toggled", g="grp_kit"); idx += 1
port(idx, "acc_on", "Accords : marche", d="0", mn="0", mx="1", props="lv2:toggled", g="grp_acc"); idx += 1
KEYS = [k + " maj" for k in ["DO","DO#","RE","MIB","MI","FA","FA#","SOL","LAB","LA","SIB","SI"]] + \
       [k + " min" for k in ["DO","DO#","RE","MIB","MI","FA","FA#","SOL","LAB","LA","SIB","SI"]]
port(idx, "key", "Accords : tonalite", d="0", mn="0", mx="23",
     props="lv2:integer , lv2:enumeration", sp=sp(KEYS), g="grp_acc"); idx += 1
port(idx, "acc_style", "Accords : grille", d="0", mn="0", mx="17",
     props="lv2:integer , lv2:enumeration",
     sp=sp(["POP","DOOWOP","BOSSA","ROCK","BALLADE","ANDALOU","AXE 2","AXE 3","AXE 4",
            "DORIEN","MIXO","ANATOLE","PACHELBEL","AUTUMN LEAVES","BLUES","BLUES RAPIDE",
            "BLUES JAZZ","BLUES MINEUR"]), g="grp_acc"); idx += 1
port(idx, "acc_voicing", "Accords : jeu", d="0", mn="0", mx="7",
     props="lv2:integer , lv2:enumeration",
     sp=sp(["PLAQUE","ARPEGE","POMPE","BASSE-ACCORD","CHARLESTON","BALLADE",
            "TRAVIS","VALSE"]), g="grp_acc"); idx += 1
port(idx, "acc_color", "Accords : couleur", d="0", mn="0", mx="3",
     props="lv2:integer , lv2:enumeration",
     sp=sp(["TRIADE","SEPTIEME","NEUVIEME","SUS4"]), g="grp_acc"); idx += 1
port(idx, "acc_hold", "Accords : mesures par accord", d="1", mn="1", mx="4",
     props="lv2:integer", g="grp_acc"); idx += 1
port(idx, "sync", "Synchro looper", d="0", mn="0", mx="4",
     props="lv2:integer , lv2:enumeration", sp=sp(["AUTO","x1/2","x1","x2","OFF"]), g="grp_temps"); idx += 1
for sym, name in (("midi_perc", "MIDI percussion"), ("midi_chord", "MIDI accords")):
    P.append("""    [
        a atom:AtomPort , lv2:OutputPort ;
        atom:bufferType atom:Sequence ;
        atom:supports midi:MidiEvent ;
        lv2:index %d ;
        lv2:symbol "%s" ;
        lv2:name "%s"
    ]""" % (idx, sym, name))
    idx += 1

# BUILD35 : synchro sur le looper (horloge MIDI et rampe CV)
P.append("""    [
        a atom:AtomPort , lv2:InputPort ;
        atom:bufferType atom:Sequence ;
        atom:supports midi:MidiEvent ;
        lv2:index %d ;
        lv2:symbol "clk_midi" ;
        lv2:name "MIDI clock" ;
        rdfs:comment "Horloge MIDI (Start, 24 ticks par noire, Stop) : TRIO cale son tempo et son temps 1 dessus. Sans horloge, il joue seul."
    ]""" % idx); idx += 1
P.append("""    [
        a lv2:CVPort , mod:CVPort , lv2:InputPort ;
        lv2:index %d ;
        lv2:symbol "clk_cv" ;
        lv2:name "Clock CV" ;
        lv2:minimum 0.0 ;
        lv2:maximum 10.0 ;
        rdfs:comment "Rampe du Looper FX : 0 V a l'arret, de 0,05 a 10 V sur chaque tour de boucle. Prioritaire sur l'horloge MIDI, precise a l'echantillon."
    ]""" % idx); idx += 1

# un bloc par son, dans l'ordre du kit : on retrouve chaque son d'un coup d'oeil
for n, (lab, k, fam) in enumerate(KIT):
    tag = "%02d %s" % (n + 1, lab)
    group("grp_" + k, tag)          # un groupe = une ligne dans les reglages
    for off, pre, word, d, mn, mx, props in (
            (0, "pad",   "frappe",  "0",   "0",   "1",   "lv2:toggled , pprops:trigger"),
            (1, "vol",   "volume",  "0.8", "0.0", "1.0", None),
            (2, "pitch", "hauteur", "1.0", "0.5", "2.0", None),
            (3, "decay", "duree",   "0.5", "0.0", "1.0", None),
            (4, "tone",  "timbre",  "1.0", "0.0", "1.0", None),
            (5, "mute",  "muet",    "0",   "0",   "1",   "lv2:toggled")):
        port(idx + off, pre + "_" + k, tag + " : " + word, d=d, mn=mn, mx=mx, props=props,
             short=lab + " " + word)
    idx += 6

# sorties de l'ecran vivant du GUI web
GOUT = []
def oport(idx, sym, name, d, mn, mx):
    P.append("""    [
        a lv2:ControlPort , lv2:OutputPort ;
        lv2:index %d ;
        lv2:symbol "%s" ;
        lv2:name "%s" ;
        lv2:default %s ;
        lv2:minimum %s ;
        lv2:maximum %s
    ]""" % (idx, sym, name, d, mn, mx))
    GOUT.append(sym)
M = NS - 1
for sym, name, d, mn, mx in [
        ("g_mode", "Ecran : mode", 0, 0, 3),
        ("g_state", "Ecran : etat", 0, -2, 1023),
        ("g_step", "Ecran : pas", -1, -2, 47),
        ("g_bar", "Ecran : mesure", 0, -2, 7),
        ("g_geom", "Ecran : geometrie", 16, -2, 8191),
        ("g_inst", "Ecran : son", 0, -2, M),
        ("g_inst_r", "Ecran : son droit", 3, -2, M),
        ("g_sel", "Ecran : choix", -1, -2, M),
        ("g_bpm", "Ecran : tempo", 100, -2, 200),
        ("g_chord", "Ecran : accord", -1, -2, 191),
        ("g_hits", "Ecran : appuis", 0, -2, 65535)]:
    oport(idx, sym, name, d, mn, mx); idx += 1
for k in range(6):
    oport(idx, "g_lane%d" % k, "Ecran : piste %d son" % (k + 1), -1, -2, M); idx += 1
    oport(idx, "g_lane%da" % k, "Ecran : piste %d pas 1-24" % (k + 1), 0, -2, 16777215); idx += 1
    oport(idx, "g_lane%db" % k, "Ecran : piste %d pas 25-48" % (k + 1), 0, -2, 16777215); idx += 1
for sym, name in [("g_style", "Ecran : style joue"), ("g_style_a", "Ecran : style A"), ("g_style_b", "Ecran : style B")]:
    oport(idx, sym, name, 0, -2, 23); idx += 1
for sym, name, mn, mx in [("g_fav", "Ecran : favori joue", -2, 7), ("g_fav_sel", "Ecran : favori choisi", -2, 7),
                          ("g_fav_used", "Ecran : favoris pleins", -2, 255), ("g_fav_a", "Ecran : favori A", -2, 7),
                          ("g_fav_b", "Ecran : favori B", -2, 7), ("g_fav_geom", "Ecran : signature du favori", -2, 4095)]:
    oport(idx, sym, name, 0, mn, mx); idx += 1
oport(idx, "g_sync", "Ecran : synchro", 0, -2, 2); idx += 1

# BUILD38 : les cinq commandes generiques, A LA FIN. On assigne deux switches
# et trois encodeurs une fois pour toutes ; l'ecran dit ce qu'ils font.
group("grp_nav", "NAVIGATION")
port(idx, "sw1", "Switch 1", d="0", mn="0", mx="1",
     props="lv2:toggled , mod:preferMomentaryOnByDefault"); idx += 1
port(idx, "sw2", "Switch 2", d="0", mn="0", mx="1",
     props="lv2:toggled , mod:preferMomentaryOnByDefault"); idx += 1
for n, what in ((1, "choisir un reglage"), (2, "regler sa valeur"), (3, "tempo")):
    port(idx, "enc%d" % n, "Encodeur %d" % n, d="0.5", mn="0.0", mx="1.0"); idx += 1

ttl = """@prefix atom:  <http://lv2plug.in/ns/ext/atom#> .\n@prefix midi:  <http://lv2plug.in/ns/ext/midi#> .\n@prefix urid:  <http://lv2plug.in/ns/ext/urid#> .\n@prefix doap:  <http://usefulinc.com/ns/doap#> .
@prefix foaf:  <http://xmlns.com/foaf/0.1/> .
@prefix hmi:   <http://moddevices.com/ns/hmi#> .
@prefix ahw:   <https://github.com/sejerpz/alabs-hmi-widgets#> .
@prefix lv2:   <http://lv2plug.in/ns/lv2core#> .
@prefix mod:   <http://moddevices.com/ns/mod#> .
@prefix rdf:   <http://www.w3.org/1999/02/22-rdf-syntax-ns#> .
@prefix rdfs:  <http://www.w3.org/2000/01/rdf-schema#> .
@prefix state: <http://lv2plug.in/ns/ext/state#> .
@prefix pprops: <http://lv2plug.in/ns/ext/port-props#> .
@prefix pg:    <http://lv2plug.in/ns/ext/port-groups#> .
@prefix units: <http://lv2plug.in/ns/extensions/units#> .

<http://moddevices.com/plugins/remy/trio-ecran>
    a lv2:Plugin , lv2:InstrumentPlugin ;
    doap:name "Trio Ecran" ;
    doap:license <http://opensource.org/licenses/isc> ;
    doap:maintainer [ foaf:name "Remy" ] ;
    lv2:minorVersion 3 ; lv2:microVersion 38 ;
    mod:brand "Remy" ; mod:label "TRIO ECRAN" ;
    lv2:optionalFeature hmi:WidgetControl , urid:map , <http://kx.studio/ns/lv2ext/control-input-port-change-request> , ahw:WidgetDraw ;
    lv2:extensionData hmi:PluginNotification , state:interface , ahw:WidgetNotification ;
    ahw:widget [
        a ahw:Widget ;
        lv2:symbol "screen" ;
        lv2:name "TRIO ECRAN" ;
        ahw:fullscreen true ;
        ahw:pixelFormat ahw:Mono1
    ] ;
    rdfs:comment "Trois facons de faire de la percussion sur deux switches : frappe libre, sequenceur au pied, lecteur de rythmes. Kit de 16 sons choisi dans l atelier. KICK, SIDESTK, TAMBOUR, MARACA, HAT, COWBELL, CLAP : AVL Drumkits par Glen MacArthur, licence CC BY-SA 3.0. RIM, SLAP, TAMB 2, CRASH : VCSL, CC0. Voir CREDITS.txt." ;
    lv2:port
%s .
""" % (" ,\n".join(P))
ttl += "".join("""
<%s#%s>
    a pg:Group ;
    lv2:index %d ;
    lv2:symbol "%s" ;
    lv2:name "%s" .
""" % (URI, gs, gi, gs, gn) for gi, (gs, gn) in enumerate(GROUPS))
open("trio.ttl", "w").write(ttl)

man = """@prefix lv2:  <http://lv2plug.in/ns/lv2core#> .
@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .

<http://moddevices.com/plugins/remy/trio-ecran>
    a lv2:Plugin ;
    lv2:binary <trio.so> ;
    rdfs:seeAlso <trio.ttl> %s.
"""
# Le manifeste AVEC GUI doit citer modgui.ttl : sans cette ligne mod-ui
# ignore le modgui et dessine sa pedale generique (BUILD19 a 22).
open("manifest.ttl", "w").write(man % ", <modgui.ttl> ")
open("manifest-nogui.ttl", "w").write(man % "")
open("gui_outputs.txt", "w").write("\n".join(GOUT) + "\n")
print("ttl ecrit, %d ports" % idx)

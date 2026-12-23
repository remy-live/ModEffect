#!/usr/bin/env python3
"""Builds the MFX Acoustic descriptor from MFX's own, so the two never drift.

Same ports, same indices, same code (compiled with -DMFX_ACOUSTIC). What
changes: the identity, the preamp's three models only, the electric-only
ports hidden from the GUI, a few defaults and names."""
import os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC, DST = os.path.join(ROOT, 'mfx.lv2'), os.path.join(ROOT, 'mfx-acoustic.lv2')
URI_E, URI_A = 'http://remy-live.github.io/lv2/mfx', 'http://remy-live.github.io/lv2/mfx-acoustic'

def block(s, sym):
    # a port block runs to its own closing bracket at four spaces of
    # indent; the scale points inside it carry brackets of their own
    i = s.index('lv2:symbol "%s"' % sym)
    a = s.rindex('\n    ', 0, i); b = s.index('\n    ]', i)
    return a, b

def hide(s, sym):
    a, b = block(s, sym)
    blk = s[a:b]
    if 'notOnGUI' in blk: return s
    if 'lv2:portProperty' in blk:
        blk = re.sub(r'lv2:portProperty ', 'lv2:portProperty pprops:notOnGUI , ', blk, count=1)
    else:
        blk = blk.rstrip() + ' ;\n        lv2:portProperty pprops:notOnGUI\n    '
    return s[:a] + blk + s[b:]

def default(s, sym, val):
    a, b = block(s, sym)
    blk = re.sub(r'lv2:default [-0-9.]+', 'lv2:default %s' % val, s[a:b], count=1)
    return s[:a] + blk + s[b:]

ttl = open(os.path.join(SRC, 'mfx.ttl')).read()
ttl = ttl.replace('<%s>' % URI_E, '<%s>' % URI_A)
ttl = ttl.replace('doap:name "MFX" ;', 'doap:name "MFX Acoustic" ;')
ttl = re.sub(r'lv2:minorVersion \d+ ;', 'lv2:minorVersion 12 ;', ttl, count=1)
ttl = ttl.replace('lv2:name "MFX SCREEN"', 'lv2:name "MFX ACOUSTIC"')
ttl = re.sub(r'(\n    rdfs:comment ")[^"]*(" ;)', r'\1Preamp, compressor, drive, octave, chorus, tremolo, delay and reverb for acoustic guitar, in one pedal walked from two footswitches. The same engine as MFX, voiced and ordered for an acoustic.\2', ttl, count=1)
ttl = ttl.replace('a lv2:Plugin , lv2:DistortionPlugin ;', 'a lv2:Plugin , lv2:SimulatorPlugin ;')

# the preamp offers the three acoustic treatments only
a, b = block(ttl, 'amp_voice')
blk = ttl[a:b]
blk = re.sub(r'lv2:default \d+ ; lv2:minimum \d+ ; lv2:maximum \d+ ;', 'lv2:default 13 ; lv2:minimum 13 ; lv2:maximum 15 ;', blk, count=1)
pts = re.findall(r'\[ rdfs:label "[^"]+" ; rdf:value (\d+) \]', blk)
keep = '[ rdfs:label "PIEZO" ; rdf:value 13 ] ,\n                       [ rdfs:label "ANTIFB" ; rdf:value 14 ] ,\n                       [ rdfs:label "BODY" ; rdf:value 15 ]'
blk = re.sub(r'lv2:scalePoint .*?\](?= ;)', 'lv2:scalePoint ' + keep, blk, count=1, flags=re.S)
ttl = ttl[:a] + blk + ttl[b:]

for sym in ('fuzz_on', 'fuzz', 'fuzz_tone', 'fuzz_level', 'fuzz_menu', 'fuzz_gate_db', 'chain_on_fuzz', 'follow_fuzz',
            'amp_bass', 'amp_treble', 'amp_presence', 'amp_bright', 'amp_cab'):
    ttl = hide(ttl, sym)
ttl = default(ttl, 'solo_body', 0)            # a compressor, flat
ttl = default(ttl, 'solo_level', 0)
ttl = re.sub(r'lv2:name "Solo ', 'lv2:name "Comp ', ttl)
ttl = re.sub(r'lv2:name "Amp ', 'lv2:name "Preamp ', ttl)

os.makedirs(os.path.join(DST, 'modgui'), exist_ok=True)
open(os.path.join(DST, 'mfx-acoustic.ttl'), 'w').write(ttl)
open(os.path.join(DST, 'manifest.ttl'), 'w').write('''@prefix lv2:  <http://lv2plug.in/ns/lv2core#> .
@prefix rdfs: <http://www.w3.org/2000/01/rdf-schema#> .

<%s>
    a lv2:Plugin ;
    lv2:binary <mfx-acoustic.so> ;
    rdfs:seeAlso <mfx-acoustic.ttl> , <modgui.ttl> .
''' % URI_A)
mg = open(os.path.join(SRC, 'modgui.ttl')).read().replace('<%s>' % URI_E, '<%s>' % URI_A)
mg = mg.replace('modgui:label "MFX"', 'modgui:label "MFX Acoustic"')
open(os.path.join(DST, 'modgui.ttl'), 'w').write(mg)
print('mfx-acoustic.lv2: descriptor written (%d scale points kept on the preamp)' % 3)

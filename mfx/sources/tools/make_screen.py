#!/usr/bin/env python3
"""The "screen" editions: MFX and MFX Acoustic with the drawn screen, under
their own URI, bundle, binary and CSS prefix, so they install NEXT TO the old
ones (BUILD47 / acoustic BUILD2) instead of replacing them.

  mfx.lv2           -> mfx-screen.lv2           <.../lv2/mfx-screen>           prefix mfxs-
  mfx-acoustic.lv2  -> mfx-acoustic-screen.lv2  <.../lv2/mfx-acoustic-screen>  prefix mfxas-

The descriptor and the GUI are copied from the built bundles (run after
`make archive acoustic-archive`), the binary is compiled by the Makefile with
-DMFX_URI. Two pedals on one pedalboard page share one stylesheet: each
edition gets its own class prefix, checked below."""
import os, re, shutil, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = 'http://remy-live.github.io/lv2/'
ED = [
    # src bundle, src ttl, dst bundle, uri src, uri dst, prefix src, prefix dst, name, label, logo
    ('mfx.lv2', 'mfx.ttl', 'mfx-screen.lv2', 'mfx', 'mfx-screen', 'mfx-', 'mfxs-',
     'MFX Screen', 'MFX SCR'),
    ('mfx-acoustic.lv2', 'mfx-acoustic.ttl', 'mfx-acoustic-screen.lv2', 'mfx-acoustic', 'mfx-acoustic-screen',
     'mfxa-', 'mfxas-', 'MFX Acoustic Screen', 'MFXA SCR'),
]
fail = 0
for sb, st, db, us, ud, ps, pd, name, label in ED:
    src, dst = os.path.join(ROOT, sb), os.path.join(ROOT, db)
    stem = db[:-4]
    if os.path.isdir(dst):
        shutil.rmtree(dst)
    os.makedirs(os.path.join(dst, 'modgui'))
    # BUILD57: the SPLICE voice is MOD / TONE3000's Splice Shifter, MIT: its notice ships with the binary
    shutil.copy(os.path.join(ROOT, 'src', 'LICENSE-SPLICE'), os.path.join(dst, 'LICENSE-SPLICE'))
    U_s, U_d = '<%s%s>' % (BASE, us), '<%s%s>' % (BASE, ud)

    ttl = open(os.path.join(src, st)).read()
    assert ttl.count(U_s) == 1, (sb, ttl.count(U_s))
    ttl = ttl.replace(U_s, U_d)
    ttl = re.sub(r'doap:name "[^"]*" ;', 'doap:name "%s" ;' % name, ttl, count=1)
    ttl = re.sub(r'mod:label "[^"]*" ;', 'mod:label "%s" ;' % label, ttl, count=1)
    ttl = re.sub(r'(lv2:symbol "screen" ; lv2:name )"[^"]*"', r'\1"%s"' % (label.split()[0] + ' SCREEN'), ttl, count=1)
    # two switches, three encoders: their names say so on the Dwarf's
    # assignment lists; the ports the screen editions no longer read keep
    # their place (and symbol) but say they are unused
    NAMES = {'nav': 'Switch 1', 'validate': 'Switch 2', 'enc1': 'Encoder 1', 'enc2': 'Encoder 2', 'enc3': 'Encoder 3',
             'select': 'Unused Select', 'pair_mode': 'Unused Pair',
             'enc4': 'Unused Encoder 4', 'enc5': 'Unused Encoder 5', 'enc6': 'Unused Encoder 6'}
    for sym, nm in NAMES.items():
        ttl, k = re.subn(r'(lv2:symbol "%s" ; lv2:name )"[^"]*"' % sym, r'\1"%s"' % nm, ttl, count=1)
        if k != 1: print('%s: port %s not found' % (db, sym)); fail += 1
    # BUILD56: the unused ones leave the assignment lists too (kept in the
    # descriptor, same index, so a pedalboard that names them still loads)
    for sym in ('select', 'pair_mode', 'enc4', 'enc5', 'enc6'):
        i = ttl.index('lv2:symbol "%s"' % sym)
        a_ = ttl.rindex('\n    ', 0, i); b_ = ttl.index('\n    ]', i)
        blk = ttl[a_:b_]
        if 'notOnGUI' in blk: continue
        if 'lv2:portProperty' in blk: blk = blk.replace('lv2:portProperty ', 'lv2:portProperty pprops:notOnGUI , ', 1)
        else: blk = blk.rstrip() + ' ;\n        lv2:portProperty pprops:notOnGUI'
        ttl = ttl[:a_] + blk + ttl[b_:]
    open(os.path.join(dst, stem + '.ttl'), 'w').write(ttl)

    man = open(os.path.join(src, 'manifest.ttl')).read().replace(U_s, U_d)
    man = man.replace('<%s.so>' % sb[:-4], '<%s.so>' % stem).replace('<%s>' % st, '<%s.ttl>' % stem)
    open(os.path.join(dst, 'manifest.ttl'), 'w').write(man)

    mg = open(os.path.join(src, 'modgui.ttl')).read().replace(U_s, U_d)
    mg = re.sub(r'modgui:label "[^"]*"', 'modgui:label "%s"' % label, mg)
    open(os.path.join(dst, 'modgui.ttl'), 'w').write(mg)

    for f in os.listdir(os.path.join(src, 'modgui')):
        a, b = os.path.join(src, 'modgui', f), os.path.join(dst, 'modgui', f)
        if f.endswith(('.html', '.css')):
            t = open(a).read()
            t = re.sub(r'(?<![A-Za-z0-9_])%s' % re.escape(ps), pd, t)
            t = re.sub(r'(MFXA?_BUILD\d+)', r'SCREEN \1', t)
            open(b, 'w').write(t)
        else:
            shutil.copy(a, b)

    # guards: the new name everywhere, the old one nowhere
    for f in ('manifest.ttl', stem + '.ttl', 'modgui.ttl'):
        t = open(os.path.join(dst, f)).read()
        if U_s in t: print('%s/%s still names %s' % (db, f, U_s)); fail += 1
    if not re.search(r'lv2:binary <%s\.so>' % re.escape(stem), man): print('%s: binary not renamed' % db); fail += 1
    for f in ('icon.html', 'style.css', 'settings.html'):
        t = open(os.path.join(dst, 'modgui', f)).read()
        for other in ('mfx-', 'mfxa-', 'mfxs-', 'mfxas-'):
            if other != pd and re.search(r'(?<![A-Za-z0-9_])%s' % re.escape(other), t):
                print('%s/modgui/%s keeps the class prefix %s' % (db, f, other)); fail += 1
    print('%s: %s, prefix %s' % (db, U_d, pd))
sys.exit(1 if fail else 0)

"""gen_gal.py : galleries of TUNER ECRAN - gal_s (the whole screen: silence, a string flat / in tune / sharp, mute, the
five looks, the modes, a foot held), gal_h (the strip TUNER HAUT)"""
from g import *
def boot(sym='screen', w=128, h=64):
    addr('step', 'sel', 'source', 'enc_mute', 'enc_look', 'enc_mode'); W('show %s 1 %d %d' % (sym, w, h)); run(0.4); snap('first'); run(2.6)
def notes():
    snap('silence')
    for name, hz in (('e2', 82.41), ('e2flat', 80.5), ('e2sharp', 84.0), ('a2', 110.0), ('g3', 196.0), ('e4', 329.63), ('far', 150.0)):
        W('tone %g 0.3' % hz); run(1.5); snap(name)
    W('tone 110 0'); run(1.5); snap('quiet')
for sym, w, h, gal in (('screen', 128, 64, 'gal_s'), ('strip', 124, 37, 'gal_h')):
    boot(sym, w, h); notes()
    W('tone 110 0.3'); run(1.0)
    press('step', 0.08, 0.5); snap('tap'); run(1.5); snap('tap2'); press('step', 0.08, 0.5); snap('tap3'); run(1.5)
    st('step', 1); run(0.3); snap('h03'); run(0.3); snap('h06'); run(0.6); snap('h12'); run(1.0); snap('h22'); st('step', 0); run(0.4); snap('hrel'); run(1.5); snap('hafter')
    for k in range(5): st('look', k); run(0.6); snap('look%d' % k)
    st('look', 1); run(0.3)
    for k in range(8): st('mode', k); run(0.6); snap('mode%d' % k)
    st('mode', 0); st('cut', 1); run(0.5); snap('cut'); st('cut', 0); st('mute_on', 0); run(0.5); snap('nomute'); st('mute_on', 1)
    turn('enc_look', 1, 0.5); snap('el1'); turn('enc_look', 1, 0.5); snap('el2'); turn('enc_mode', 1, 0.5); snap('em1'); turn('enc_mode', -2, 0.5); snap('em2'); press('enc_mute', 0.08, 0.5); snap('emute')
    st('pn_show', 1)
    for k, ch in enumerate('Tuner'): st('pn1_%d' % k, ord(ch))
    run(0.3); snap('tag'); run(1.2); snap('tag2')
    out(gal)

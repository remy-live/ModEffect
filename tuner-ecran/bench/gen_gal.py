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

# gal_l: the five looks, flash gone - silence, flat, a little flat, in tune, sharp, far - in AUTO then string by string
def looks(name, sym='screen', w=128, h=64):
    boot(sym, w, h)
    for mode in (0, 2, 3):
        st('mode', mode); run(1.6)
        for lk in range(5):
            st('look', lk); W('tone 110 0'); run(1.8); snap('m%dl%d_sil' % (mode, lk))
            for nm, hz in (('flat', 107.5), ('near', 109.6), ('ok', 110.0), ('sharp', 112.2), ('low', 82.41), ('far', 150.0)):
                W('tone %g 0.3' % hz); run(1.3); snap('m%dl%d_%s' % (mode, lk, nm))
                if lk == 2: run(0.11); snap('m%dl%d_%sb' % (mode, lk, nm))
    out(name)
looks('gal_l'); looks('gal_lh', 'strip', 124, 37)
# gal_p: six strings at once
def poly(name, sym='screen', w=128, h=64):
    boot(sym, w, h); st('mode', 1); run(1.6); snap('sil')
    for nm, hz in (('e', 82.41), ('eflat', 81.0), ('a', 110.0), ('asharp', 111.5), ('d', 146.83), ('g', 196.0), ('b', 246.94), ('e4', 329.63), ('e4s', 333.0)):
        W('tone %g 0.3' % hz); run(1.2); snap(nm); run(0.2); snap(nm + 'b')
    W('tone 110 0'); run(0.3); snap('rel'); run(1.5); snap('rel2')
    st('step', 1); run(0.6); snap('h06'); run(0.8); snap('h14'); run(1.2); snap('h26'); st('step', 0); run(0.3); snap('hr'); run(1.5)
    st('cut', 1); run(0.3); snap('cut'); run(1.5); snap('cut2'); st('cut', 0); run(1.6)
    for lk in range(5): st('look', lk); run(1.6); snap('look%d' % lk)
    out(name)
poly('gal_p'); poly('gal_ph', 'strip', 124, 37)
# gal_x: the probes, the foot held in each mode, the flashes at several ages, the cut frame, latch
def extra(name, sym='screen', w=128, h=64):
    boot(sym, w, h); W('tone 110 0.3'); run(1.0)
    for k in (1, 2, 3):
        st('probe', k); run(0.7); snap('probe%d' % k); press('step', 0.2, 0.3); snap('probe%dp' % k)
    st('probe', 0); run(1.0)
    for mode in (0, 1, 2):
        st('mode', mode); run(1.6)
        st('step', 1)
        for i, t in enumerate((0.2, 0.3, 0.4, 0.6, 0.8, 0.8)): run(t); snap('m%dh%d' % (mode, i))
        st('step', 0); run(0.05); snap('m%dr' % mode); run(0.5); snap('m%dr2' % mode); run(1.5)
        st('mode', mode); run(0.5)
    st('mode', 0); run(1.6)
    press('step', 0.08, 0.05); snap('mute0'); run(0.3); snap('mute1'); run(0.5); snap('mute2'); run(0.5); snap('mute3'); W('tone 110 0'); run(1.0); snap('mute_sil')
    for lk in range(5): st('look', lk); run(1.5); snap('mutelook%d' % lk)
    W('tone 109 0.3'); run(1.0); snap('mute_flat'); press('step', 0.08, 0.2); snap('sound0'); run(1.0); snap('sound1')
    for s in ('source', 'source', 'source'): press(s, 0.08, 0.4); snap('src')
    st('ref_a', 432); run(1.0); snap('ref'); st('ref_a', 440); st('look', 1); run(1.5)
    for k in range(6): turn('enc_mode', 1, 0.3); snap('em%d' % k); run(1.4); snap('em%db' % k)
    out(name)
extra('gal_x'); extra('gal_xh', 'strip', 124, 37)
# gal_q: the sharps (A#2, F#3, C#4) in each look - in tune, flat, sharp - whole page and strip; then other sizes of page
def sharps(name, sym='screen', w=128, h=64):
    boot(sym, w, h)
    for lk in range(5):
        st('look', lk); run(1.6)
        for nm, hz in (('as', 116.54), ('asf', 115.3), ('ass', 118.2), ('fs', 185.0), ('fsf', 183.0), ('cs', 277.18), ('css', 280.5)):
            W('tone %g 0.3' % hz); run(1.3); snap('l%d_%s' % (lk, nm))
    st('look', 1); st('cut', 1); run(1.5); snap('cut'); st('probe', 2); run(0.6); snap('cutprobe'); st('probe', 0); st('cut', 0); run(1.5)
    for s in range(3): press('source', 0.08, 1.4); snap('src%d' % s)
    out(name)
sharps('gal_q'); sharps('gal_qh', 'strip', 124, 37); sharps('gal_q96', 'screen', 96, 48)

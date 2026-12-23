"""gen_b.py : gal_n (the page's name), gal_g (grids in other time signatures, many bars, many lanes), gal_m (muted sound, loop under PERCU, pending mode)"""
from g import *
def name(s):
    for i in range(16): st('pn1_%d' % i, ord(s[i]) if i < len(s) else 0)
# the name of the page
boot(); st('mode', 0); run(0.5); snap('a')
st('pn_show', 1); name('MY TRIO'); run(0.02); snap('n0'); run(0.5); snap('n1'); run(0.6); snap('n2')
name('my trio two'); run(0.3); snap('lower'); run(1.0); snap('gone')
name('  LEAD SPACES   '); run(0.3); snap('spaces'); run(1.0)
name('SIXTEEN LETTERS!'); run(0.3); snap('long16'); run(1.0)
name('BAD~CHAR'); run(0.3); snap('tilde'); run(1.0)
hide(1); run(0.4); show(); run(0.1); snap('again'); run(0.5); snap('again2'); run(0.7); snap('again3')
turn('enc1', 2, 0.2); name('OVER LIST'); run(0.3); snap('overlist'); run(1.0)
name('X'); run(0.3); snap('one'); st('pn_show', 0); run(0.1); snap('off'); run(0.5)
name('HIDDEN'); run(0.3); snap('hidden'); st('pn_show', 1); run(0.1); snap('on'); run(1.2)
name(''); run(0.3); snap('empty'); hide(1); run(0.3); show(); run(0.2); snap('emptyshow')
st('mode', 1); run(0.3); name('SEQ PAGE'); press('hit_r', 0.05, 0.4); press('hit_r', 0.05, 0.3); press('hit_l', 0.05, 0.1); snap('seq'); run(1.0); snap('seq2')
out('gal_n')
# grids
def seq_some(n=5):
    press('hit_r', 0.05, 0.35); press('hit_r', 0.05, 0.35)
    for k in range(n): press('hit_l', 0.05, 0.2 + 0.07 * k)
    press('hit_r', 0.05, 0.2); press('hit_l', 0.05, 0.25); press('hit_l', 0.05, 0.4); press('hit_r', 0.05, 0.2); press('hit_l', 0.05, 0.3)
    press('hit_r', 0.05, 0.2); press('hit_l', 0.05, 0.3)
boot(); st('mode', 1); run(0.5)
for num, den, bars in ((3, 4, 2), (6, 8, 2), (12, 8, 1), (5, 4, 4), (7, 8, 8), (2, 4, 1), (9, 8, 3), (12, 4, 2), (4, 4, 8)):
    st('sig_num', num); st('sig_den', den); st('bars', bars); run(0.09); snap('t%d_%d_%d' % (num, den, bars)); run(0.31); snap('s%d_%d_%d' % (num, den, bars))
    seq_some(); snap('r%d_%d_%d' % (num, den, bars)); run(0.9); snap('q%d_%d_%d' % (num, den, bars)); run(1.7); snap('p%d_%d_%d' % (num, den, bars))
    hold('hit_r', 1.6, 0.4); press('hit_l', 0.05, 0.3); hold('hit_l', 1.6, 0.5); hold('hit_r', 1.6, 0.5)
st('mode', 2); run(0.5)
for num, den, bars, sty in ((3, 4, 2, 4), (6, 8, 2, 9), (4, 4, 4, 13), (5, 4, 2, 20), (12, 8, 1, 23)):
    st('sig_num', num); st('sig_den', den); st('bars', bars); st('style', sty); run(0.4); snap('ys%d_%d_%d' % (num, den, bars))
    press('hit_r', 0.05, 0.4); press('hit_r', 0.05, 0.9); snap('yr%d_%d_%d' % (num, den, bars)); run(1.3); snap('yq%d_%d_%d' % (num, den, bars))
    hold('hit_r', 1.6, 0.6); press('hit_l', 0.05, 0.3); press('hit_r', 0.05, 0.3); press('hit_l', 0.05, 0.3); press('hit_r', 0.05, 0.5); snap('yp%d_%d_%d' % (num, den, bars)); run(0.8); snap('yo%d_%d_%d' % (num, den, bars))
    hold('hit_r', 1.6, 0.5); press('hit_l', 0.05, 0.5)
out('gal_g')
# muted sound, a loop under PERCU, a mode that waits for the end of the cycle
boot(); st('mode', 0); run(0.5); st('mute_kick', 1); run(0.3); snap('muted'); press('hit_l', 0.05, 0.02); snap('mutedhit'); st('mute_kick', 0); run(0.3)
for i in range(1, 16, 2): st('mute_' + 'kick kick_ac stomp snare rim sidestick cajon_slap tambour tambour2 maraca hat hat_lofi cowbell crash clap doigts'.split()[i], 1)
run(0.3); snap('half'); press('hit_r', 0.05, 0.3); snap('halfnext'); hold('hit_r', 1.6, 0.6); snap('halfpair'); press('hit_r', 0.05, 0.3); press('hit_l', 0.05, 0.3); snap('halfsel'); hold('hit_l', 1.6, 0.6)
hold('hit_l', 1.6, 0.6)
st('mode', 2); run(0.4); press('hit_r', 0.05, 0.4); press('hit_r', 0.05, 0.6); snap('rh'); st('mode', 0); run(0.1); snap('then'); run(3.2); snap('under'); press('hit_l', 0.05, 0.02); snap('underhit'); run(0.7); snap('under2')
hold('hit_r', 3.2, 0.2); snap('thenseq'); run(3.0); snap('seqnow'); st('mode', 3); run(0.2); snap('thenfav'); run(3.0); snap('favnow')
out('gal_m')

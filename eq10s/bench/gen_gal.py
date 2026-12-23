"""gen_gal.py : galleries of EQ10S's drawn screen - gal_r (the ring: ten bands, VOLUME, PRESET, MEMORY, LINK; gain, width),
gal_f (the feet: short, long), gal_m (memories: store, rename, cancel), gal_c (the old Curve widget)"""
from g import *
def enc_turn(sym, n, after=0.3):       # these encoders are integer ports 0..10000 around 5000: one notch = 1
    v = enc.get(sym, 5000)
    for _ in range(abs(n)): v += 1 if n > 0 else -1; st(sym, v); run(0.05)
    enc[sym] = v; run(after)
def boot(sym='screen', w=128, h=64):
    addr('sw1', 'sw2', 'enc1', 'enc2', 'enc3'); W('show %s 1 %d %d' % (sym, w, h)); run(2.0); W('tone 440 0.3')
boot(); snap('boot')
for k in range(15): enc_turn('enc1', 1); snap('r%02d' % k)
enc_turn('enc1', -12); snap('b3'); enc_turn('enc2', 12); snap('g1'); enc_turn('enc2', -30); snap('g2'); enc_turn('enc3', 8); snap('q1'); enc_turn('enc3', -20); snap('q2')
run(3.0); snap('rest')
out('gal_r')
boot(); press('sw1', 0.08, 0.4); snap('sw1'); press('sw1', 0.08, 0.4); snap('sw1b'); press('sw2', 0.08, 0.4); snap('sw2'); press('sw2', 0.08, 0.4); snap('sw2b')
st('sw1', 1); run(0.3); snap('h1a'); run(0.5); snap('h1b'); run(0.8); snap('h1c'); st('sw1', 0); run(0.4); snap('h1d'); run(2.0); snap('h1e')
st('sw2', 1); run(0.3); snap('h2a'); run(0.5); snap('h2b'); run(0.8); snap('h2c'); st('sw2', 0); run(0.4); snap('h2d'); run(2.0); snap('h2e')
press('sw1', 0.08, 0.4); snap('x1'); press('sw2', 0.08, 0.4); snap('x2'); press('sw1', 0.08, 0.4); snap('x3'); press('sw2', 0.08, 0.4); snap('x4')
out('gal_f')
boot(); enc_turn('enc1', 11); snap('preset'); enc_turn('enc2', 2); snap('p2'); enc_turn('enc3', 1); snap('p3'); enc_turn('enc1', 1); snap('mem'); enc_turn('enc2', 2); snap('m2'); enc_turn('enc3', 1); snap('m3'); enc_turn('enc3', 3); snap('m4'); enc_turn('enc2', 1); snap('m5')
press('sw1', 0.08, 0.4); snap('m6'); press('sw2', 0.08, 0.4); snap('m7'); run(2.0); snap('m8'); enc_turn('enc1', 1); snap('link'); enc_turn('enc2', 1); snap('l2'); enc_turn('enc1', -3); snap('vol'); enc_turn('enc2', -5); snap('v2')
out('gal_m')
boot('curve', 124, 37); snap('boot')
for k in range(14): enc_turn('enc1', 1); snap('r%02d' % k)
enc_turn('enc2', 12); snap('g1'); press('sw1', 0.08, 0.4); snap('sw1')
out('gal_c')
# gal_c2 : the Curve widget in the states the B34 added - the memories walked at the foot, renaming with OK and CANCEL, the hold of switch 1
boot('curve', 124, 37); enc_turn('enc1', 3); enc_turn('enc2', 8)
st('sw1', 1); run(0.3); snap('h0'); run(0.5); snap('h1'); run(0.7); snap('h2'); run(0.4); snap('h3'); run(0.3); snap('h4'); st('sw1', 0); run(0.4); snap('mems')
press('sw1', 0.08, 0.4); snap('next'); st('sw1', 1); run(0.9); snap('prevh'); st('sw1', 0); run(0.4); snap('prev'); press('sw1', 0.08, 0.4); press('sw1', 0.08, 0.4); snap('n2'); press('sw2', 0.08, 0.3); snap('go'); run(1.5); snap('gone')
st('sw1', 1); run(1.2); st('sw1', 0); run(0.3); snap('saved'); run(1.2)
enc_turn('enc1', 9); snap('memory'); enc_turn('enc3', 1); snap('e0'); enc_turn('enc3', 3); snap('e1'); enc_turn('enc2', 3); enc_turn('enc3', -4); snap('e2'); enc_turn('enc2', 5); snap('ok'); enc_turn('enc2', 1); snap('cancel'); enc_turn('enc3', 1); snap('same'); run(1.3)
enc_turn('enc3', 1); enc_turn('enc2', 8); enc_turn('enc3', 1); snap('named'); run(1.3); snap('after')
out('gal_c2')

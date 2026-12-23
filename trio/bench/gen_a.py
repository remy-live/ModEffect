from g import *
# a1: the four modes, hits on both switches and on the pads, no screen
addr('hit_l', 'hit_r', 'sw1', 'sw2', 'enc1', 'enc2', 'enc3'); run(2.2)
for m in range(4):
    st('mode', m); run(0.5)
    for k in range(3): press('hit_l', 0.06, 0.3); press('hit_r', 0.06, 0.2)
    hold('hit_l', 1.2, 0.5); hold('hit_r', 1.2, 0.5); run(2.0)
for p in 'kick snare hat clap crash doigts'.split(): press('pad_' + p, 0.05, 0.4)
out('a1')
# s1: the screen in each mode, sw1 / sw2 short and long, the three encoders
addr('hit_l', 'hit_r', 'sw1', 'sw2', 'enc1', 'enc2', 'enc3'); show(); run(2.5); snap()
for m in range(4):
    st('mode', m); run(0.6); snap()
    press('sw1'); snap(); press('sw2'); snap(); turn('enc1', 2); snap(); turn('enc2', 2); snap(); turn('enc3', 2); snap()
    hold('sw1', 1.2, 0.4); snap(); hold('sw2', 1.2, 0.4); snap(); press('hit_l'); press('hit_r'); snap(); run(1.5); snap()
out('s1')

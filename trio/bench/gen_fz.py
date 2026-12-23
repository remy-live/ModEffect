"""gen_fz.py seed [n] : a random session for TRIO - feet short, long and double, encoders, modes, pads, settings, and from seed 30 a looper's clock (MIDI, CV) that comes and goes - a snapshot after each gesture"""
import sys, random
from g import *
seed = int(sys.argv[1]); random.seed(seed)
ALL = [l.split()[1] for l in open('r47.txt') if int(l.split()[0]) < 170]
if seed % 3 == 0: addr(*ALL)
else: addr('hit_l', 'hit_r', 'sw1', 'sw2', 'enc1', 'enc2', 'enc3')
scr = seed % 4 != 1
run(2.2)
if scr: show(); run(0.4)
st('mode', seed % 4); run(0.3)
FEET = ['hit_l', 'hit_r', 'sw1', 'sw2']
def one():
    r = random.random()
    if r < 0.30: press(random.choice(FEET), random.choice([0.04, 0.08, 0.2]), random.choice([0.12, 0.25, 0.4]))
    elif r < 0.40: hold(random.choice(FEET), random.choice([0.7, 1.0, 1.6, 2.5, 3.3, 5.4]), 0.3)
    elif r < 0.46: f = random.choice(FEET); press(f, 0.05, 0.08); press(f, 0.05, 0.3)
    elif r < 0.62: turn(random.choice(ENC1), random.choice([-5, -2, -1, 1, 1, 2, 4, 9]))
    elif r < 0.67: st('mode', random.randint(0, 3)); run(0.4)
    elif r < 0.72: press('pad_' + random.choice('kick snare hat clap rim maraca doigts'.split()), 0.05, 0.2)
    elif r < 0.80:
        s, lo, hi = random.choice([('tempo', 40, 200), ('style', 0, 23), ('bars', 1, 8), ('sig_num', 2, 12), ('snd_l', 0, 15), ('snd_r', 0, 15), ('fav_slot', 1, 8), ('sel_inst', 0, 15), ('key', 0, 23), ('acc_style', 0, 17), ('acc_voicing', 0, 7), ('acc_color', 0, 3), ('acc_hold', 1, 4), ('sync', 0, 4)])
        st(s, random.randint(lo, hi)); run(0.3)
    elif r < 0.84: s = random.choice(['acc_on', 'perc_midi', 'sel_on', 'mute_kick', 'mute_snare']); enc[s] = 1 - enc.get(s, 0); st(s, enc[s]); run(0.2)
    elif r < 0.87: st(random.choice(['master', 'metro_level', 'sel_vol', 'vol_kick', 'decay_snare', 'tone_hat']), random.random()); run(0.2)
    elif r < 0.90 and scr: hide(1); run(0.3); show(); run(0.3)
    elif r < 0.93 and seed >= 30: W('clock %g' % random.choice([0, 0, 80, 100, 120, 160, -1])); run(random.choice([0.3, 1.2]))
    elif r < 0.95 and seed >= 30: W('ramp %g' % random.choice([0, 1.6, 2.4, 3.2])); run(random.choice([0.4, 2.8]))
    else: run(random.choice([0.4, 1.3, 2.6]))
for k in range(int(sys.argv[2]) if len(sys.argv) > 2 else 50): one(); snap()
out('fz%d' % seed)

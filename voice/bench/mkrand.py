#!/usr/bin/env python3
"""mkrand.py seed [program] : a sound script - random values on every sound setting, 3 s, twice (a change while it plays)"""
import sys, random
random.seed(int(sys.argv[1])); prog = int(sys.argv[2]) if len(sys.argv) > 2 else 0
SOUND = set("in_gain low_cut gate_on gate comp_on comp de_ess_on de_ess de_ess_freq eq_on body mid_freq presence air drive_on drive pitch_on pitch pitch_mix harm_on harm_1 harm_2 harm_mix doubler_on doubler spread voices mod_on modulation mod_speed feedback_on feedback delay_on delay_time delay_repeats delay_mix reverb_on reverb reverb_mix fx fx_2 mute output grille_on grille_width grille_buzz grille_tone use_eq use_grille use_drive use_double use_mod use_delay use_reverb grille_mix comp_level de_ess_level eq_level drive_gate grille_gate harm_3 harm_4 harm_spread".split())
rows = [l.split() for l in open('r21.txt')]
def draw():
    for i, s, lo, hi, df, fl in rows:
        if s not in SOUND: continue
        lo, hi = float(lo), float(hi)
        if 'toggled' in fl: v = 1 if random.random() < (0.1 if s == 'mute' else 0.75) else 0
        elif 'integer' in fl: v = random.randint(int(lo), int(hi))
        elif s == 'gate': v = random.choice([-80, -60, -45, -30])
        elif s == 'output': v = random.uniform(-6, 3)
        elif s == 'in_gain': v = random.uniform(-6, 12)
        else: v = lo + (hi - lo) * random.random()
        print('set %s %.4f' % (s, v))
print('set program %d' % prog); print('run 0.5'); draw(); print('run 3.0'); draw(); print('run 3.0')

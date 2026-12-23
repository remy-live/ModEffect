"""gen_fz.py seed : a random session - feet, encoders, clicks, pages shown and hidden, web switches, sounds - with a snapshot after each gesture"""
import sys, random
from g import *
seed = int(sys.argv[1]); random.seed(seed)
shown = {1: False, 2: False}
ALL = [l.split()[1] for l in open('r21.txt') if int(l.split()[0]) < 129]
if seed % 3 == 0: addr(*ALL)
else: addr(*FEET1, *ENC1, *FEET2, *ENC2)
if seed % 4 == 1: st('lock_foot', 1)
if seed % 5 == 2:
    for i, ch in enumerate('STAGE'): st('pn1_%d' % i, ord(ch)); st('pn2_%d' % i, ord(ch) + 1)
    st('pn_show', 1)
run(2.3); show(1 + seed % 2); shown[1 + seed % 2] = True; run(0.4)
web_k = [0]
def one():
    r = random.random()
    if r < 0.16: press(random.choice(['nav', 'validate']), random.choice([0.05, 0.1, 0.3]), 0.25)
    elif r < 0.24: hold('nav', random.choice([0.9, 1.3, 2.2, 3.0]), 0.3)
    elif r < 0.30: press(random.choice(['next_user', 'fav_browse']), random.choice([0.05, 0.2]), 0.25)
    elif r < 0.35: hold(random.choice(['next_user', 'fav_browse', 'validate']), random.choice([0.7, 1.0, 1.4]), 0.3)
    elif r < 0.55: turn(random.choice(ENC1 + ENC2), random.choice([-6, -2, -1, 1, 1, 2, 5, 12]))
    elif r < 0.60:
        p = random.choice([1, 2])
        if shown[p]: hide(p); shown[p] = False
        else: show(p); shown[p] = True
        run(0.3)
    elif r < 0.66: s = random.choice(['p1_clk1', 'p1_clk2', 'p1_clk3', 'p2_clk1', 'p2_clk2', 'p2_clk3']); enc[s] = 1 - enc.get(s, 0); st(s, enc[s]); run(0.25)
    elif r < 0.72: st('program', random.choice([0, 0, 3, 17, 28, 40, 44, 58, 71, 73, 75, 78])); run(0.5)
    elif r < 0.77: st('user_slot', random.randint(1, 6)); run(0.1); press('save', 0.08, 0.4)
    elif r < 0.82: s = random.choice(['fx', 'fx_2', 'mute', 'doubler_on', 'delay_on', 'grille_on', 'gate_on', 'lock_delay', 'lock_gate', 'lock_foot', 'use_delay', 'use_eq']); enc[s] = 1 - enc.get(s, 1); st(s, enc[s]); run(0.25)
    elif r < 0.86: press(random.choice(['ab', 'tap', 'fav_1', 'fav_3', 'fav_6']), 0.06, 0.3)
    elif r < 0.90: st(random.choice(['gate', 'delay_time', 'output', 'cycle', 'slot_name']), random.choice([-50, 1, 3, 250, -6, 5])); run(0.3)
    elif r < 0.94: web_k[0] += 1; st('web_slot', random.randint(1, 6)); st('web_char', random.choice([65, 66, 49, 32, 8, 1, 2, 90])); st('web_strobe', web_k[0]); run(0.1)
    else: run(random.choice([0.5, 1.7, 2.5]))
for k in range(int(sys.argv[2]) if len(sys.argv) > 2 else 45): one(); snap()
out('fz%d' % seed)

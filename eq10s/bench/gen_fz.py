"""gen_fz.py seed [n] : a random session for EQ10S - the two switches (clicks, the STORE zone, the long hold), the three
encoders, the web page's ports (bands of both inputs, volume, input, link, bypass, memory, store, factory curves), sound,
the widget coming and going (the whole screen, or the old Curve), the page's name - a snapshot after each gesture.
Writes fz<seed>.txt (symbols, for one.sh)."""
import sys, random
seed = int(sys.argv[1]); n = int(sys.argv[2]) if len(sys.argv) > 2 else 60; random.seed(seed)
P = {}
for l in open('r34.txt'):
    i, sym, lo, hi, df, prop = l.split()
    P[sym] = (float(lo), float(hi), float(df), prop)
L = []; cur = {s: p[2] for s, p in P.items()}; k = [0]
def W(s): L.append(s)
def st(s, v): cur[s] = v; W('set %s %g' % (s, v))
def run(t): W('run %g' % t)
def snap(): k[0] += 1; W('snap s%03d' % k[0])
def press(s, t, after): st(s, 1); run(t); st(s, 0); run(after)
def turn(s, steps, quick=False):
    for _ in range(abs(steps)):
        v = cur[s] + (1 if steps > 0 else -1)
        if v > 10000 or v < 0: v = 5000
        st(s, v); run(0.03 if quick else 0.09)
    run(0.2)
BANDS = [s for s in P if s.startswith(('gain_', 'q_', 'gain2_', 'q2_'))]
widget = [None, 'screen 1 128 64', 'screen 1 128 64', 'curve 1 124 37'][seed % 4]
for s in ('sw1', 'sw2', 'enc1', 'enc2', 'enc3'): W('addr %s' % s)
run(1.2)
if widget: W('show ' + widget)
run(0.6)
state = {'shown': bool(widget)}
def one():
    r = random.random()
    if r < 0.22: press(random.choice(['sw1', 'sw1', 'sw2']), random.choice([0.04, 0.08, 0.3, 0.9, 1.4, 2.3, 3.0]), random.choice([0.15, 0.4, 1.2]))
    elif r < 0.62: turn(random.choice(['enc1', 'enc1', 'enc2', 'enc2', 'enc3']), random.choice([-6, -3, -2, -1, 1, 1, 2, 3, 7, 13]), random.random() < 0.4)
    elif r < 0.70: s = random.choice(BANDS); st(s, round(P[s][0] + random.random() * (P[s][1] - P[s][0]), 1)); run(0.3)
    elif r < 0.73: st('volume', round(-24 + random.random() * 30, 1)); run(0.3)
    elif r < 0.77: s = random.choice(['input', 'link', 'bypass']); st(s, 1 - cur[s]); run(0.4)
    elif r < 0.80: st('preset', random.randint(0, 7)); run(0.4)
    elif r < 0.83: press('store', 0.1, 0.4)
    elif r < 0.87: st(random.choice(['fact_1', 'fact_2']), random.randint(0, 8)); run(0.5)
    elif r < 0.90:
        if widget: W('hide 1' if state['shown'] else 'show ' + widget); state['shown'] = not state['shown']; run(0.4)
        else: run(0.4)
    elif r < 0.93:
        name = random.choice(['EQ VOICE', 'Guitar', 'A', '']); st('pn_show', 1 if name else random.choice([0, 1]))
        for j in range(16): st('pn1_%d' % j, ord(name[j]) if j < len(name) else 0)
        run(0.5)
    elif r < 0.96: W('tone %d %g' % (random.choice([110, 440, 2500]), random.choice([0, 0.02, 0.3, 0.9, 1.5]))); run(0.5)
    else: run(random.choice([0.5, 1.4, 3.2, 12.5]))
for _ in range(n): one(); snap()
open('fz%d.txt' % seed, 'w').write('\n'.join(L) + '\n')

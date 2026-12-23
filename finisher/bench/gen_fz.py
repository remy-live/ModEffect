"""gen_fz.py seed [n] : a random session for Finisher - the two feet, the three encoders of the page, NAV and ADJUST,
STORE, routing, levels, settings of both lanes, presets and favourites, bypass and match, the drawn screen coming and
going - a snapshot after each gesture. Writes fz<seed>.txt (symbols, for one.sh)."""
import sys, random
seed = int(sys.argv[1]); n = int(sys.argv[2]) if len(sys.argv) > 2 else 60; random.seed(seed)
P = {}
for l in open('r14.txt'):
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
        v = cur[s] + (0.005 if steps > 0 else -0.005)
        if v > 1 or v < 0: v = 0.5
        st(s, v); run(0.03 if quick else 0.09)
    run(0.2)
KNOBS = ['enc1', 'enc2', 'enc3'] * 3 + ['nav', 'adjust']
FEET = ['sw1', 'sw2', 'sw2', 'sw1', 'store']
SKIP = set(KNOBS) | set(FEET) | {'route', 'preset', 'fav', 'input', 'bypass', 'match', 'pn_show'} | {s for s in P if s.startswith('pn1_')}
FLOATS = [s for s, p in P.items() if p[3] == '-' and s not in SKIP]
for s in (['sw1', 'sw2', 'enc1', 'enc2', 'enc3'] + (['nav', 'adjust', 'store'] if seed % 3 == 0 else [])): W('addr %s' % s)
scr = seed % 4 != 1
run(1.2)
if scr: W('show screen 1 128 64')
run(0.6)
def one():
    r = random.random()
    if r < 0.22: press(random.choice(FEET), random.choice([0.04, 0.08, 0.3, 1.2]), random.choice([0.15, 0.4]))
    elif r < 0.60: turn(random.choice(KNOBS), random.choice([-6, -3, -2, -1, 1, 1, 2, 3, 7]), random.random() < 0.4)
    elif r < 0.66: st('route', random.randint(0, 5)); run(0.4)
    elif r < 0.72: s = random.choice(FLOATS); st(s, P[s][0] + random.random() * (P[s][1] - P[s][0])); run(0.3)
    elif r < 0.76: st('preset', random.randint(0, 9)); run(0.5)
    elif r < 0.80: st('fav', random.randint(1, 8)); run(0.4)
    elif r < 0.84: st('input', random.randint(1, 2)); run(0.3)
    elif r < 0.88: s = random.choice(['bypass', 'match']); st(s, 1 - cur[s]); run(0.4)
    elif r < 0.91:
        if scr[0] if isinstance(scr, list) else False: pass
        W('hide 1' if state['scr'] else 'show screen 1 128 64'); state['scr'] = not state['scr']; run(0.4)
    elif r < 0.94:
        name = random.choice(['FINISH', 'MIX', 'A', '']); st('pn_show', 1 if name else 0)
        for j in range(16): st('pn1_%d' % j, ord(name[j]) if j < len(name) else 0)
        run(0.5)
    elif r < 0.97: W('tone %d %g' % (random.choice([110, 440, 2500]), random.choice([0, 0.02, 0.3, 0.9, 1.5]))); run(0.5)
    else: run(random.choice([0.5, 1.4, 3.2]))
state = {'scr': scr}
for _ in range(n): one(); snap()
open('fz%d.txt' % seed, 'w').write('\n'.join(L) + '\n')

"""gen_fz.py seed [n] [ports.txt] [prefix] : a random session for MFX - feet short, held and let go at every length, encoders,
settings, chain, scenes, pair, tap, the two drawn screens coming and going, a note for the tuner - with a snapshot after
each gesture and in the middle of each hold. Writes fz<seed>.txt (port numbers, for fz.sh)."""
import sys, random
seed = int(sys.argv[1]); n = int(sys.argv[2]) if len(sys.argv) > 2 else 60; random.seed(seed)
P = {}
for l in open(sys.argv[3] if len(sys.argv) > 3 else 'ports77.txt'):
    i, sym, d, kind, lo, hi, df, prop = l.split()
    if d == 'in' and kind == 'ctl': P[sym] = (int(i), float(lo), float(hi), float(df), prop)
L = []; cur = {s: p[3] for s, p in P.items()}; k = [0]
def W(s): L.append(s)
def st(s, v): cur[s] = v; W('set %d %g' % (P[s][0], v))
def run(t): W('run %g' % t)
def snap(): k[0] += 1; W('snap s%03d' % k[0])
def press(s, t, after):
    st(s, 1)
    if t > 0.25: run(t * 0.5); snap(); run(t * 0.5)
    else: run(t)
    st(s, 0); run(after)
def turn(s, steps):
    for _ in range(abs(steps)): st(s, min(1, max(0, cur[s] + (0.005 if steps > 0 else -0.005)))); run(0.05)
    run(0.2)
FEET = ['nav', 'validate'] * 4 + [s for s in ('nav2', 'validate2', 'tap', 'page2', 'scene_next', 'web_nav', 'web_validate') if s in P]
ENC = ['enc1', 'enc2', 'enc3'] * 3 + [s for s in ('enc4', 'enc5', 'enc6', 'web_enc1', 'web_enc2', 'web_enc3') if s in P]
SKIP = set(FEET) | set(ENC) | {'cpu_show', 'select', 'pair_mode', 'mc_test'}       # cpu_show writes a measure of time on the faces
FLOATS = [s for s, p in P.items() if p[4] == '-' and s not in SKIP]
INTS = [s for s, p in P.items() if 'I' in p[4] and 'T' not in p[4] and s not in SKIP]
TOGS = [s for s, p in P.items() if 'T' in p[4] and s not in SKIP]
HMI = [s for s in ('nav', 'validate', 'enc1', 'enc2', 'enc3', 'select', 'drive_on', 'fuzz_on', 'chorus_on', 'delay_on', 'solo_on', 'trem_on', 'octave_on') if s in P]
for s in (HMI if seed % 3 == 0 else HMI[:5]): W('addr %d' % P[s][0])
scr = [seed % 4 != 1, seed % 4 == 3]
run(1.6)
for j in (0, 1):
    if scr[j]: W('show %s %d 128 64' % (('screen', 'screen2')[j], j + 1))
run(0.4)
def one():
    r = random.random()
    if r < 0.26: press(random.choice(FEET), random.choice([0.04, 0.08, 0.15]), random.choice([0.12, 0.25, 0.4]))
    elif r < 0.44: press(random.choice(FEET), random.choice([0.3, 0.45, 0.6, 0.75, 0.9, 1.1, 1.6, 2.3, 3.2]), random.choice([0.15, 0.4]))
    elif r < 0.48: f = random.choice(FEET); press(f, 0.05, 0.08); press(f, 0.05, 0.3)
    elif r < 0.50: a, b = random.sample(['nav', 'validate'], 2); st(a, 1); run(0.1); st(b, 1); run(random.choice([0.2, 1.0])); snap(); st(a, 0); run(0.1); st(b, 0); run(0.3)
    elif r < 0.66: turn(random.choice(ENC), random.choice([-5, -2, -1, 1, 1, 2, 4, 9]))
    elif r < 0.71: st('select', random.randint(1, 10)); run(0.3)
    elif r < 0.75: s = random.choice(FLOATS); st(s, P[s][1] + random.random() * (P[s][2] - P[s][1])); run(0.2)
    elif r < 0.81: s = random.choice(INTS); st(s, random.randint(int(P[s][1]), int(max(P[s][1], min(P[s][2], 12))))); run(0.25)
    elif r < 0.86: s = random.choice(TOGS); st(s, 1 - cur[s]); run(0.25)
    elif r < 0.88: st('pair_mode', 1 - cur['pair_mode']); run(0.3)
    elif r < 0.92:
        j = random.randint(0, 1)
        if scr[j]: W('hide %d' % (j + 1))
        else: W('show %s %d 128 64' % (('screen', 'screen2')[j], j + 1))
        scr[j] = not scr[j]; run(0.3)
    elif r < 0.95: W('tone %g %g' % (random.choice([0, 82.4, 110, 146.8, 196, 247, 329.6, 331.5]), random.choice([0.05, 0.3]))); run(0.6)
    else: run(random.choice([0.4, 1.3, 2.6]))
for _ in range(n): one(); snap()
open('%s%d.txt' % (sys.argv[4] if len(sys.argv) > 4 else 'fz', seed), 'w').write('\n'.join(L) + '\n')

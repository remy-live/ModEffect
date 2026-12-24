"""gen_fz.py seed [n] : a random session for TUNER ECRAN - notes (in tune, off, far, silence), the foot (short, medium,
long, very long), the contacts, the web page's knobs, the three encoders, the probes, the page drawn (whole or the strip,
coming and going), its name - a snapshot after each gesture. Writes fz<seed>.txt."""
import sys, random
seed = int(sys.argv[1]); n = int(sys.argv[2]) if len(sys.argv) > 2 else 70; random.seed(seed)
L = []; k = [0]; cur = {}; enc = {'enc_look': 0.5, 'enc_mode': 0.5}
def W(s): L.append(s)
def st(s, v): cur[s] = v; W('set %s %g' % (s, v))
def run(t): W('run %g' % t)
def snap(): k[0] += 1; W('snap s%03d' % k[0])
area = [None, 'screen 1 128 64', 'strip 1 124 37', 'screen 1 128 64', None, 'screen 1 128 64', 'strip 1 128 64', 'screen 1 96 48'][seed % 8]
if random.random() < 0.3: st('look', random.randrange(5))
if random.random() < 0.3: st('mode', random.randrange(8))
if random.random() < 0.2: st('cut', 1)
for s in ('step', 'sel', 'source', 'wheel'):
    if random.random() < 0.85: W('addr %s' % s)
run(0.6)
if area: W('show ' + area)
run(0.6); shown = [bool(area)]
NOTES = [82.41, 110.0, 146.83, 196.0, 246.94, 329.63]
def one():
    r = random.random()
    if r < 0.22:
        f = random.choice(NOTES) * random.choice([1, 1, 1, 0.985, 1.012, 0.996, 1.003, 0.94, 1.3, 2.0])
        W('tone %g %g' % (f, random.choice([0, 0.02, 0.3, 0.3, 0.6]))); run(random.choice([0.3, 0.8, 1.5]))
    elif r < 0.42:
        st('step', 1); run(random.choice([0.04, 0.1, 0.3, 0.45, 0.7, 1.2, 1.8, 2.6, 3.5])); st('step', 0); run(random.choice([0.1, 0.4, 1.2]))
    elif r < 0.48: s = random.choice(['source', 'sel']); st(s, 1 - cur.get(s, 0)); run(0.4)
    elif r < 0.51: st('wheel', random.randrange(25)); run(0.4)
    elif r < 0.57: st('look', random.randrange(5)); run(random.choice([0.2, 0.7]))
    elif r < 0.63: st('mode', random.randrange(8)); run(random.choice([0.2, 0.9]))
    elif r < 0.67: st('cut', 1 - cur.get('cut', 0)); run(0.5)
    elif r < 0.80:
        s = random.choice(['enc_look', 'enc_mode']); m = random.choice([-3, -1, -1, 1, 1, 2])
        for _ in range(abs(m)):
            v = enc[s] + (0.005 if m > 0 else -0.005)
            if not 0 <= v <= 1: v = 0.5
            enc[s] = v; st(s, v); run(random.choice([0.02, 0.05, 0.3]))
        run(0.3)
    elif r < 0.85: st('enc_mute', 1 - cur.get('enc_mute', 0)); run(0.5)
    elif r < 0.88: st('mute_on', 1 - cur.get('mute_on', 1)); run(0.3)
    elif r < 0.90: st('ref_a', random.choice([415, 432, 440, 442, 466])); run(0.6)
    elif r < 0.92: st('long_ms', random.choice([150, 400, 900])); run(0.2)
    elif r < 0.94: st('probe', random.choice([0, 0, 1, 2, 3])); run(0.6)
    elif r < 0.97:
        nm = random.choice(['TUNER', 'Accord', 'A', 'page 3', '', 'ABCDEFGHIJKLMNOP'])
        for i in range(16): st('pn1_%d' % i, ord(nm[i]) if i < len(nm) else 0)
        st('pn_show', random.choice([1, 1, 0])); run(random.choice([0.2, 0.6, 1.3]))
    elif area:
        if shown[0]: W('hide 1'); run(0.5)
        else: W('show ' + area); run(0.4)
        shown[0] = not shown[0]
    else: run(0.5)
    snap()
for _ in range(n): one()
open('fz%d.txt' % seed, 'w').write('\n'.join(L) + '\n')

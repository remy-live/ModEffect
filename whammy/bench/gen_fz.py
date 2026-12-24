"""gen_fz.py seed [n] : a random session for Stage Whammy - the seven bend buttons (short, held, overlapping), the side
selectors, the three screen encoders (notches off their centre, the plugin puts them back), the web page's ports (times,
octaves, dry, engine, target), notes, the widget coming and going (whole, or a smaller area), the page's name - a
snapshot after each gesture. Writes fz<seed>.txt (symbols, for one.sh)."""
import sys, random
seed = int(sys.argv[1]); n = int(sys.argv[2]) if len(sys.argv) > 2 else 70; random.seed(seed)
L = []; k = [0]; cur = {}
def W(s): L.append(s)
def st(s, v): cur[s] = v; W('set %s %g' % (s, v))
def run(t): W('run %g' % t)
def snap(): k[0] += 1; W('snap s%03d' % k[0])
BTN = ['wham_hi', 'wham_lo', 'wham_uni', 'wham_hi2', 'wham_hi3', 'wham_lo2', 'wham_lo3']
SEL = ['step_target', 'sel_hi', 'sel_lo']
TIMES = ['rise_ms', 'fall_ms', 'rise_lo_ms', 'fall_lo_ms', 'time_ms']
C = {'scr_side': (0.5, 0.005), 'scr_go': (1500, 15.0), 'scr_back': (1500, 15.0)}
area = ['128 64', '128 64', '128 64', None, '128 64', '96 48', '128 64', '128 40'][seed % 8]
for s in BTN + SEL + ['target', 'progress', 'rise_ms', 'fall_ms']:
    if random.random() < 0.8: W('addr %s' % s)
run(0.7)
if area: W('show whammy 1 ' + area)
run(0.5); W('tone 196 0.3'); run(0.3)
shown = [bool(area)]
def notch(s, m):
    c, step = C[s]
    for _ in range(abs(m)):
        st(s, c + (step if m > 0 else -step) * random.choice([1, 1, 1, 2, 3])); run(random.choice([0.02, 0.05, 0.12, 0.45]))
def one():
    r = random.random()
    if r < 0.25:
        b = random.choice(BTN); st(b, 1); run(random.choice([0.03, 0.1, 0.3, 0.7, 1.5, 3.5]))
        if random.random() < 0.25: b2 = random.choice(BTN); st(b2, 1); run(0.3); st(b2, 0); run(0.2)
        if random.random() < 0.3: snap()
        st(b, 0); run(random.choice([0.05, 0.3, 1.0, 3.2]))
    elif r < 0.33: s = random.choice(SEL); st(s, 1); run(0.08); (st(s, 0) if random.random() < 0.8 else None); run(0.3)
    elif r < 0.63: notch(random.choice(['scr_side', 'scr_side', 'scr_go', 'scr_go', 'scr_back']), random.choice([-9, -4, -2, -1, -1, 1, 1, 2, 3, 6, 30])); run(random.choice([0.1, 0.5, 0.7]))
    elif r < 0.72: st(random.choice(TIMES), random.choice([0, 1, 4, 20, 120, 300, 305, 995, 1000, 1337, 2990, 3000, round(random.random() * 3000, 1)])); run(0.3)
    elif r < 0.78: s = random.choice(['range', 'range_lo']); st(s, 1 - cur.get(s, 0)); run(random.choice([0.1, 0.5, 0.8]))
    elif r < 0.81: st('dry', random.choice([0, 25, 50, 100])); run(0.2)
    elif r < 0.85: st('engine', 1 - cur.get('engine', 0)); run(0.3)
    elif r < 0.88: st('target', 1 - cur.get('target', 0)); run(0.3)
    elif r < 0.91: W('tone %g %g' % (random.choice([82.4, 110, 196, 329.6, 440, 659.3]), random.choice([0.05, 0.3, 0.6]))); run(0.2)
    elif r < 0.95:
        nm = random.choice(['WHAMMY', 'Solo', 'A', 'page 2 lead', '', 'ABCDEFGHIJKLMNOP'])
        for i in range(16): st('pn1_%d' % i, ord(nm[i]) if i < len(nm) else 0)
        st('pn_show', random.choice([1, 1, 0])); run(random.choice([0.2, 0.6, 1.3]))
    elif area:
        if shown[0]: W('hide 1'); run(0.4)
        else: W('show whammy 1 ' + area); run(0.3)
        shown[0] = not shown[0]
    else: run(0.5)
    snap()
for _ in range(n): one()
open('fz%d.txt' % seed, 'w').write('\n'.join(L) + '\n')

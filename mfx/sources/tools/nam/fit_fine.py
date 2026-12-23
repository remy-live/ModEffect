"""Fine fit of an MFX amp onto a NAM capture.
1. response: 25 third-octave bands, regularised least squares on a 60-point
   grid, re-measured through the real (nonlinear) amp, five rounds;
2. saturation: gain and master on a two-stage grid, against the distortion
   curves at 110 and 440 Hz, with the correction in place;
3. response again, since the gain moves the tone a little."""
import numpy as np, json, subprocess, sys
FS = 48000
T = json.load(open('/tmp/namfit/targets_fine.json'))
FREQS, LEVELS = T["freqs"], T["levels"]
VOICE = {"SUPER": 16, "TWIN": 17, "DELUXE": 6, "JC": 11, "AC30": 3}
CAB = {"SUPER": 0, "TWIN": 3, "DELUXE": 2, "JC": 3, "AC30": 3}
MF = [50*2**(k/3) for k in range(25)]; Q = 3.0

def tone(f, db, dur=0.4):
    t = np.arange(int(dur * FS)) / FS
    return (10 ** (db / 20) * np.sin(2 * np.pi * f * t)).astype(np.float32)
def part(y, f):
    n = len(y); t = np.arange(n) / FS
    return 2 * np.abs(np.sum(y * np.exp(-2j * np.pi * f * t))) / n
XB = {}          # key -> list of [f, q, g], the free bands
def run(key, gain, master, match, x):
    xb = XB.get(key, [])
    flat = []
    for k in range(6):
        flat += (xb[k] if k < len(xb) else [1000.0, 1.0, 0.0])
    args = ["./amp_proc", str(VOICE[key]), "%.4f" % gain, "%.4f" % master, "0.5", "0.5", "0.5",
            "0.4", "0.55", "0", str(CAB[key])] + ["%.3f" % g for g in match] + ["%.3f" % v for v in flat]
    out = subprocess.run(args, input=np.concatenate([np.zeros(2000, np.float32), x]).tobytes(),
                         capture_output=True).stdout
    return np.frombuffer(out, np.float32)[-int(0.2 * FS):]
def resp(key, gain, master, match):
    return np.array([20 * np.log10(part(run(key, gain, master, match, tone(f, -36)), f) / 10 ** (-36 / 20) + 1e-12)
                     for f in FREQS])
def thd(key, gain, master, match, f):
    v = []
    for db in LEVELS:
        y = run(key, gain, master, match, tone(f, db))
        a1 = part(y, f); hs = [part(y, f * k) for k in range(2, 9)]
        v.append(100 * np.sqrt(sum(h * h for h in hs)) / (a1 + 1e-12))
    return v
def thd_err(key, g, m, match, t):
    e = 0
    for f in (110, 440):
        a = np.log10(np.array(thd(key, g, m, match, f)) + 0.3); b = np.log10(np.array(t["thd_%d" % f]) + 0.3)
        e += np.mean((a - b) ** 2)
    return e
def band_db(f0, freqs, g=1.0, q=None):
    q = Q if q is None else q
    A = 10 ** (g / 40); w0 = 2 * np.pi * f0 / FS; al = np.sin(w0) / (2 * q)
    b = [1 + al * A, -2 * np.cos(w0), 1 - al * A]; a = [1 + al / A, -2 * np.cos(w0), 1 - al / A]
    z = np.exp(-1j * 2 * np.pi * np.array(freqs) / FS)
    return 20 * np.log10(np.abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)))
B = np.stack([band_db(f, FREQS) for f in MF], axis=1)
def fit_resp(key, gain, master, match, t, rounds=5, lam=0.15):
    tr = np.array(t["resp"]); tr = tr - tr.max()
    for _ in range(rounds):
        r = resp(key, gain, master, list(match)); r = r - r.max()
        d = tr - r
        # regularised least squares: no wild opposite pairs like -15.6 / +12.1
        step = np.linalg.solve(B.T @ B + lam * np.eye(len(MF)), B.T @ d)
        match = np.clip(match + 0.9 * step, -20, 20)
    r = resp(key, gain, master, list(match)); r = r - r.max()
    return match, np.abs(tr - r)

keys = sys.argv[1:] or list(VOICE)
try: res = json.load(open('/tmp/namfit/fit_fine.json'))
except Exception: res = {}
old = json.load(open('/tmp/namfit/fit.json'))
for key in keys:
    t = T["amps"][key]
    gain, master = old[key]["gain"], old[key]["master"]
    match = np.zeros(25)
    match, _ = fit_resp(key, gain, master, match, t, rounds=3)
    best = (thd_err(key, gain, master, list(match), t), gain, master)
    for g in np.linspace(0, 1, 11):
        for m in (0.2, 0.4, 0.6, 0.8, 1.0):
            e = thd_err(key, g, m, list(match), t)
            if e < best[0]: best = (e, g, m)
    _, g0, m0 = best
    for g in (g0 - 0.05, g0, g0 + 0.05):
        for m in (m0 - 0.1, m0, m0 + 0.1):
            if 0 <= g <= 1 and 0.1 <= m <= 1:
                e = thd_err(key, g, m, list(match), t)
                if e < best[0]: best = (e, g, m)
    _, gain, master = best
    match, err = fit_resp(key, gain, master, match, t, rounds=5)
    tr = np.array(t["resp"]); tr = tr - tr.max()
    XB[key] = []
    for _ in range(6):
        r = resp(key, gain, master, list(match)); r = r - r.max(); d = tr - r
        i = int(np.argmax(np.abs(d)))
        if abs(d[i]) < 1.5: break
        best = None
        for q in (1.5, 3.0, 5.0, 8.0, 12.0):
            shape = band_db(FREQS[i], FREQS, 1.0, q)
            gg = float(np.clip(d[i] / max(shape[i], 1e-6), -24, 24))
            e = np.mean((d - band_db(FREQS[i], FREQS, gg, q)) ** 2)
            if best is None or e < best[0]: best = (e, q, gg)
        XB[key].append([float(FREQS[i]), best[1], best[2]])
    # a last pass of the regular bands around the free ones
    match, err = fit_resp(key, gain, master, match, t, rounds=2)
    res[key] = {"xb": XB[key],"gain": float(gain), "master": float(master), "match": [float(v) for v in match],
                "err_mean": float(err.mean()), "err_max": float(err.max())}
    tn = [t["thd_110"][i] for i in (2, 4, 5, 6)]; tm = thd(key, gain, master, list(match), 110)
    print("== %-6s ecart moyen %.2f dB, pire %.1f dB | gain %.2f master %.2f | %d bandes libres" % (key, err.mean(), err.max(), gain, master, len(XB[key])))
    print("   THD 110 Hz a -30/-18/-12/-6 : NAM " + " ".join("%.1f" % v for v in tn)
          + "  MFX " + " ".join("%.1f" % tm[i] for i in (2, 4, 5, 6)))
    json.dump(res, open('/tmp/namfit/fit_fine.json', 'w'))

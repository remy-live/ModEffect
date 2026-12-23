import numpy as np, json, subprocess, sys
sys.path.insert(0, '/tmp/namfit')
from measure import measure, FREQS, LEVELS
T = json.load(open('/tmp/namfit/targets.json'))
FS = 48000
VOICE = {"SUPER": 16, "TWIN": 17, "DELUXE": 6, "JC": 11, "AC30": 3}
CAB = {"SUPER": 0, "TWIN": 3, "DELUXE": 2, "JC": 3, "AC30": 3}   # 4X10, 2X12, 1X12
MF = [80, 200, 500, 1200, 3000, 6000, 9000]

def run(key, gain, master, match, x):
    args = ["./amp_proc", str(VOICE[key]), "%.4f" % gain, "%.4f" % master, "0.5", "0.5", "0.5",
            "0.4", "0.55", "0", str(CAB[key])] + ["%.3f" % g for g in match]
    pad = np.zeros(2000, dtype=np.float32)
    out = subprocess.run(args, input=np.concatenate([pad, x]).astype(np.float32).tobytes(),
                         capture_output=True).stdout
    return np.frombuffer(out, dtype=np.float32)

def mine(key, gain, master, match):
    return measure(lambda x: run(key, gain, master, match, x))

def thd_err(m, t):
    a = np.log10(np.array(m["thd_110"]) + 0.3); b = np.log10(np.array(t["thd_110"]) + 0.3)
    c = np.log10(np.array(m["thd_440"]) + 0.3); d = np.log10(np.array(t["thd_440"]) + 0.3)
    return float(np.mean((a - b) ** 2) + np.mean((c - d) ** 2))

def band_db(f0, freqs, g=1.0, q=1.0):
    # response of one peaking band in dB, sampled at freqs (RBJ peaking EQ)
    A = 10 ** (g / 40); w0 = 2 * np.pi * f0 / FS; al = np.sin(w0) / (2 * q)
    b = [1 + al * A, -2 * np.cos(w0), 1 - al * A]; a = [1 + al / A, -2 * np.cos(w0), 1 - al / A]
    w = 2 * np.pi * np.array(freqs) / FS; z = np.exp(-1j * w)
    H = (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)
    return 20 * np.log10(np.abs(H))

import sys as _s
KEYS = _s.argv[1:] or ["SUPER", "TWIN"]
try: result = json.load(open("/tmp/namfit/fit.json"))
except Exception: result = {}
for key in KEYS:
    t = T[key]
    # 1. the gain structure, on the distortion curve (match bands flat)
    best = None
    for gain in np.linspace(0.0, 1.0, 11):
        for master in (0.4, 0.6, 0.8, 1.0):
            e = thd_err(mine(key, gain, master, [0] * 7), t)
            if best is None or e < best[0]: best = (e, gain, master)
    _, gain, master = best
    for gain2 in np.linspace(max(0, gain - 0.08), min(1, gain + 0.08), 5):
        e = thd_err(mine(key, gain2, master, [0] * 7), t)
        if e < best[0]: best = (e, gain2, master)
    _, gain, master = best
    # 2. the response, three rounds of least squares on the dB residual
    match = np.zeros(7)
    basis = np.stack([band_db(f, FREQS) for f in MF], axis=1)
    for it in range(3):
        m = mine(key, gain, master, list(match))
        r_m = np.array(m["resp"]); r_t = np.array(t["resp"])
        resid = (r_t - r_t.max()) - (r_m - r_m.max())
        step, *_ = np.linalg.lstsq(basis, resid, rcond=None)
        match = np.clip(match + 0.8 * step, -18, 18)
    m = mine(key, gain, master, list(match))
    r_m = np.array(m["resp"]); r_t = np.array(t["resp"])
    err_db = np.abs((r_t - r_t.max()) - (r_m - r_m.max()))
    result[key] = {"gain": float(gain), "master": float(master), "match": [float(v) for v in match]}
    print("==", key, "gain %.2f master %.2f" % (gain, master))
    print("   bandes  ", " ".join("%+5.1f" % v for v in match))
    print("   Hz      ", " ".join("%5d" % f for f in FREQS))
    print("   NAM     ", " ".join("%5.1f" % v for v in r_t - r_t.max()))
    print("   MFX     ", " ".join("%5.1f" % v for v in r_m - r_m.max()))
    print("   ecart moyen %.1f dB, pire %.1f dB" % (err_db.mean(), err_db.max()))
    print("   THD NAM ", " ".join("%5.1f" % v for v in t["thd_110"]))
    print("   THD MFX ", " ".join("%5.1f" % v for v in m["thd_110"]))
json.dump(result, open('/tmp/namfit/fit.json', 'w'))

import numpy as np, json
FS = 48000
FREQS = [60, 80, 110, 160, 250, 400, 600, 900, 1400, 2200, 3400, 5000, 7000, 9000]
LEVELS = [-42, -36, -30, -24, -18, -12, -6]
def tone(f, db, dur=0.5):
    t = np.arange(int(dur * FS)) / FS
    return (10 ** (db / 20) * np.sin(2 * np.pi * f * t)).astype(np.float32)
def part(y, f):
    n = len(y); t = np.arange(n) / FS
    return 2 * np.abs(np.sum(y * np.exp(-2j * np.pi * f * t))) / n
def measure(process):
    """process: callable(signal) -> output of the same length (tail aligned)"""
    out = {}
    # response at a level where it stays clean
    resp = []
    for f in FREQS:
        x = tone(f, -36); y = process(x); y = y[-int(0.25 * FS):]
        resp.append(20 * np.log10(part(y, f) / 10 ** (-36 / 20) + 1e-12))
    out["resp"] = resp
    # distortion and gain against level, at 110 Hz and 440 Hz
    for f in (110, 440):
        thd, gain, h2, h3 = [], [], [], []
        for db in LEVELS:
            x = tone(f, db); y = process(x); y = y[-int(0.25 * FS):]
            a1 = part(y, f); hs = [part(y, f * k) for k in range(2, 9)]
            thd.append(100 * np.sqrt(sum(h * h for h in hs)) / (a1 + 1e-12))
            gain.append(20 * np.log10(a1 / 10 ** (db / 20) + 1e-12))
            h2.append(20 * np.log10(hs[0] / (a1 + 1e-12) + 1e-12)); h3.append(20 * np.log10(hs[1] / (a1 + 1e-12) + 1e-12))
        out["thd_%d" % f] = thd; out["gain_%d" % f] = gain; out["h2_%d" % f] = h2; out["h3_%d" % f] = h3
    return out

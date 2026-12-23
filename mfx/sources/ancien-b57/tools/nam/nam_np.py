"""WaveNet (NAM 0.7 / A2) forward pass in numpy, ported from the official
neural-amp-modeler 0.13.0 source (_layer_array.py, _wavenet.py, _conv.py):
valid (unpadded) dilated Conv1d, input mixer from the conditioning signal,
LeakyReLU, layer 1x1, residual; head rechannel conv; head_scale.
Weight order: rechannel, then per layer (conv w+b, mixer w, layer1x1 w+b),
then head rechannel (w+b), then head_scale. No FiLM, no gating: the
captures checked below use neither."""
import json, numpy as np

def conv1d(x, w, b=None, d=1):
    # x: (Cin, L), w: (Cout, Cin, K) -> (Cout, L - (K-1)d), no padding
    cout, cin, k = w.shape
    L = x.shape[1] - (k - 1) * d
    y = np.zeros((cout, L), dtype=np.float32)
    for j in range(k):
        y += w[:, :, j] @ x[:, j * d : j * d + L]
    if b is not None: y += b[:, None]
    return y

class WaveNet:
    def __init__(self, model):
        cfg = model["config"]; wts = np.asarray(model["weights"], dtype=np.float32)
        assert len(cfg["layers"]) == 1
        la = cfg["layers"][0]
        C, B, cond = la["channels"], la.get("bottleneck", la["channels"]), la["condition_size"]
        assert B == C and not la["head1x1"]["active"] and la["layer1x1"]["active"]
        assert all(g == "none" for g in la["gating_mode"])
        self.slopes = [a["negative_slope"] for a in la["activation"]]
        self.dil = la["dilations"]; self.ks = la["kernel_sizes"]
        i = 0
        def take(shape):
            nonlocal i
            n = int(np.prod(shape)); a = wts[i:i + n].reshape(shape); i += n; return a
        self.rechannel = take((C, la["input_size"], 1))
        self.layers = []
        for k, d in zip(self.ks, self.dil):
            cw = take((B, C, k)); cb = take((B,))
            mw = take((B, cond, 1))
            lw = take((C, B, 1)); lb = take((C,))
            self.layers.append((cw, cb, mw, lw, lb, d))
        hk = la["head"]["kernel_size"]
        self.hw = take((la["head"]["out_channels"], B, hk)); self.hb = take((la["head"]["out_channels"],))
        self.head_scale = float(wts[i]); i += 1
        self.n_used, self.n_total = i, len(wts)

    def __call__(self, sig):
        x = np.asarray(sig, dtype=np.float32)[None, :]
        c = x
        h = conv1d(x, self.rechannel)
        rf = 1 + sum((k - 1) * d for k, d in zip(self.ks, self.dil))
        out_len = x.shape[1] - (rf - 1)
        head = None
        for (cw, cb, mw, lw, lb, d), s in zip(self.layers, self.slopes):
            z = conv1d(h, cw, cb, d)
            mix = conv1d(c, mw)[:, -z.shape[1]:]
            z = z + mix
            post = np.where(z > 0, z, s * z)
            lo = conv1d(post, lw, lb)
            ht = post[:, -out_len:]
            head = ht if head is None else head[:, -out_len:] + ht
            h = h[:, -lo.shape[1]:] + lo
        y = conv1d(head, self.hw, self.hb)
        return self.head_scale * y[0]

def load(path):
    d = json.load(open(path))
    return [(s["max_value"], WaveNet(s["model"])) for s in d["config"]["submodels"]]

"""g.py : helpers to write bench scripts (import in a gen_*.py; S() collects, out(name) writes)"""
L = []; enc = {}; cnt = [0]
def W(s): L.append(s)
def run(t): W('run %g' % t)
def st(sym, v): W('set %s %g' % (sym, v))
def addr(*syms):
    for s in syms: W('addr %s' % s)
def press(sym, t=0.08, after=0.3): st(sym, 1); run(t); st(sym, 0); run(after)
def hold(sym, t, after=0.3): press(sym, t, after)
def turn(sym, n, after=0.15):
    v = enc.get(sym, 0.5)
    for _ in range(abs(n)):
        v += 0.005 if n > 0 else -0.005
        if v > 1 or v < 0: v = 0.5; st(sym, v); run(0.02); v += 0.005 if n > 0 else -0.005
        st(sym, v); run(0.03)
    enc[sym] = v; run(after)
def snap(name=None):
    cnt[0] += 1; W('snap %s' % (name or 's%03d' % cnt[0]))
def show(p): W('show page%d %d 128 64' % (p, p))
def hide(p): W('hide %d' % p)
FEET1 = ('nav', 'validate'); ENC1 = ('fx_enc1', 'fx_enc2', 'fx_enc3'); FEET2 = ('next_user', 'fav_browse'); ENC2 = ('enc_slot', 'enc_param', 'enc_value')
def boot(page=1, t=2.5):
    addr(*FEET1, *ENC1, *FEET2, *ENC2); show(page); run(t)
def out(name): open(name + '.txt', 'w').write('\n'.join(L) + '\n'); L.clear(); enc.clear(); cnt[0] = 0

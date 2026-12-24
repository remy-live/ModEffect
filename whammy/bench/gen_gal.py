"""gen_gal.py : a1 (no widget: every foot button, selectors, times, both engines, dry - sound and text), gal_w (the drawn
screen: rest, bends both ways, the four fields, times, octaves, the page's name)"""
from g import *
FEET = ('wham_hi', 'wham_lo', 'wham_uni', 'step_target', 'sel_hi', 'sel_lo', 'wham_hi2', 'wham_hi3', 'wham_lo2', 'wham_lo3')
def sound(): W('tone 196 0.3')
addr(*FEET, 'target', 'progress', 'rise_ms', 'fall_ms', 'time_ms'); run(1.0); sound(); run(0.5)
for b in ('wham_hi', 'wham_lo', 'wham_uni'): st(b, 1); run(0.6); st(b, 0); run(0.7)
press('step_target', 0.08, 0.3); st('wham_uni', 1); run(0.5); st('wham_uni', 0); run(0.6)
press('sel_hi', 0.08, 0.3); press('sel_lo', 0.08, 0.3); st('target', 1); run(0.3); st('target', 0); run(0.3)
st('rise_ms', 50); st('fall_ms', 900); run(0.2); st('wham_hi2', 1); run(0.4); st('wham_hi2', 0); run(1.2)
st('time_ms', 120); run(0.2); st('wham_lo3', 1); run(0.4); st('wham_hi3', 1); run(0.4); st('wham_lo3', 0); run(0.3); st('wham_hi3', 0); run(0.5)
st('range', 1); st('range_lo', 1); st('rise_lo_ms', 700); run(0.2); st('wham_hi', 1); run(0.5); st('wham_hi', 0); run(0.5); st('wham_lo', 1); run(0.9); st('wham_lo', 0); run(0.6)
st('dry', 40); run(0.2); st('wham_hi', 1); run(0.5); st('wham_hi', 0); run(0.5); st('dry', 0)
st('engine', 1); run(0.3); st('wham_hi', 1); run(0.6); st('wham_hi', 0); run(0.6); st('wham_lo', 1); run(0.9); st('wham_lo', 0); run(0.8)
W('tone 82.4 0.5'); st('range', 0); run(0.2); st('wham_hi', 1); run(0.6); st('wham_hi', 0); run(0.6); st('engine', 0); run(0.3); st('wham_hi', 1); run(0.6); st('wham_hi', 0); run(0.6)
out('a1')
C = {'scr_side': 0.5, 'scr_go': 1500, 'scr_back': 1500}
def t(sym, n, after=0.5):      # a relative encoder: each notch moves the port off its centre, the plugin puts it back
    step = 0.005 if sym == 'scr_side' else 15.0
    for _ in range(abs(n)): st(sym, C[sym] + (step if n > 0 else -step)); run(0.12)
    run(after)

# a2: no widget - the three encoders, read by the requests the plugin makes of the host
addr(*FEET, 'target', 'progress', 'rise_ms', 'fall_ms', 'time_ms'); run(1.0); W('tone 196 0.3'); run(0.5)
t('scr_side', 1); t('scr_go', 1); st('wham_hi', 1); run(0.9); st('wham_hi', 0); run(0.6)
t('scr_side', -1); t('scr_go', 3); t('scr_back', -2); t('scr_go', -70); t('scr_go', 9); t('scr_back', 40)
t('scr_side', -1); t('scr_go', 1); st('wham_lo', 1); run(1.2); st('wham_lo', 0); run(1.0); t('scr_go', 1); t('scr_back', 1)
t('scr_side', -3); t('scr_side', 2); st('wham_uni', 1); run(0.5); st('wham_uni', 0); run(0.6); t('scr_side', 5); t('scr_go', -1); st('wham_uni', 1); run(0.5); st('wham_uni', 0); run(0.6)
press('step_target', 0.08, 0.4); t('scr_go', 2); press('sel_hi', 0.08, 0.4); t('scr_back', -3); st('target', 1); run(0.4); t('scr_go', -4)
st('scr_go', 1700); run(0.05); st('scr_go', 1800); run(0.6); st('scr_side', 0.52); run(0.8); st('range', 1); run(0.3); st('range', 0); run(0.8)
out('a2')

def bend(b, name, times=(0.1, 0.2, 0.4)):
    st(b, 1)
    for k, d in enumerate(times): run(d); snap('%s%d' % (name, k))
    st(b, 0); run(0.1); snap(name + 'r'); run(0.9)
addr(*FEET); W('show whammy 1 128 64'); run(0.3); snap('first'); run(2.2); sound(); snap('rest')
bend('wham_hi', 'hi'); bend('wham_lo', 'lo')
t('scr_side', 1); snap('f3'); t('scr_go', 1); snap('f3two'); bend('wham_hi', 'hi2_'); t('scr_back', 1); snap('f3back')
t('scr_side', -1); snap('f2'); t('scr_go', 3); snap('f2go'); t('scr_back', -4); snap('f2back'); t('scr_go', 80); snap('f2max'); t('scr_back', -80); snap('f2min'); bend('wham_hi', 'hi3_', (0.05, 0.3))
t('scr_side', -1); snap('f1'); t('scr_go', -12); snap('f1go'); t('scr_back', 30); snap('f1back'); bend('wham_lo', 'lo2_')
t('scr_side', -1); snap('f0'); t('scr_go', 1); snap('f0two'); bend('wham_lo', 'lo3_', (0.2, 0.5)); t('scr_side', -1); snap('f0stay')
t('scr_side', 3); snap('f3b'); bend('wham_uni', 'uni'); t('scr_go', 1); snap('f3one'); t('scr_side', -3); t('scr_go', 1); snap('f0one')
press('step_target', 0.08, 0.4); snap('step'); press('sel_lo', 0.08, 0.4); snap('sello'); press('sel_hi', 0.08, 0.4); snap('selhi'); st('target', 1); run(0.4); snap('target')
st('range', 1); st('range_lo', 1); run(0.4); snap('two2'); st('time_ms', 2000); run(0.4); snap('time'); st('rise_ms', 0); st('fall_lo_ms', 1234); run(0.4); snap('odd')
st('engine', 1); run(0.4); snap('poly'); bend('wham_hi', 'polyhi', (0.3,)); st('dry', 50); run(0.3); snap('dry')
st('pn_show', 1)
for k, ch in enumerate('Whammy'): st('pn1_%d' % k, ord(ch))
run(0.3); snap('tag'); run(1.2); snap('tag2'); W('hide 1'); run(0.4); W('show whammy 1 128 64'); run(0.3); snap('again'); run(4.0); snap('idle')
out('gal_w')

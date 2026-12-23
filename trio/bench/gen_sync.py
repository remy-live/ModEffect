"""gen_sync.py : TRIO following a looper - sy_m (MIDI clock: start, tempo, stop, ticks that cease), sy_c (the CV ramp of a loop), sy_x (the sync setting: AUTO, x1/2, x1, x2, OFF)"""
from g import *
def clock(b): W('clock %g' % b)
def ramp(p): W('ramp %g' % p)
def play_some(tag):
    press('hit_r', 0.05, 0.6); snap(tag + 'a'); run(0.9); snap(tag + 'b'); press('hit_r', 0.05, 0.5); snap(tag + 'c'); press('hit_l', 0.05, 0.6); snap(tag + 'd'); press('hit_l', 0.05, 0.7); snap(tag + 'e')
# MIDI clock
boot(); st('mode', 2); run(0.5); snap('idle')
clock(100); run(0.3); snap('clk'); run(1.2); snap('clk2'); play_some('r')
clock(140); run(1.5); snap('faster'); clock(0); run(0.6); snap('stopped'); run(1.0)
clock(90); run(1.0); snap('again'); press('hit_r', 0.05, 0.8); snap('again2'); clock(-1); run(0.5); snap('ceased'); run(1.5); snap('alone')
st('mode', 1); run(2.5); clock(120); run(1.0); snap('seq'); press('hit_r', 0.05, 0.5); snap('seqstart')
for k in range(5): press('hit_l', 0.05, 0.22)
snap('seqhits'); press('hit_r', 0.05, 0.3); press('hit_l', 0.05, 0.4); run(1.0); snap('seq2'); hold('hit_r', 1.6, 0.4); press('hit_l', 0.05, 0.5); snap('seqstop'); press('hit_l', 0.05, 0.5); snap('seqplay')
st('mode', 0); run(2.5); snap('percu'); press('hit_l', 0.05, 0.3); clock(0); run(1.0); snap('percustop')
st('mode', 3); run(0.5); clock(100); run(1.0); snap('favs'); press('hit_r', 0.05, 0.5); snap('favs2'); clock(0); run(0.5)
out('sy_m')
# the CV ramp
boot(); st('mode', 2); run(0.5)
ramp(2.4); run(0.4); snap('ramp'); run(2.6); snap('ramp2'); run(2.5); snap('ramp3'); play_some('r')
ramp(1.6); run(4.0); snap('faster'); ramp(0); run(0.8); snap('stopped'); run(1.0)
ramp(3.0); run(6.5); snap('again'); press('hit_r', 0.05, 0.9); snap('again2')
st('mode', 1); run(3.5); snap('seq'); press('hit_r', 0.05, 0.5)
for k in range(5): press('hit_l', 0.05, 0.22)
snap('seqhits'); run(1.5); snap('seq2'); ramp(0); run(1.0); snap('seqstopped')
out('sy_c')
# the sync setting
boot(); st('mode', 2); run(0.5); clock(100); run(1.5); press('hit_r', 0.05, 0.6)
for v in (1, 2, 3, 4, 0, 2):
    st('sync', v); run(0.3); snap('s%da' % v); run(1.3); snap('s%db' % v)
    if v == 4: press('hit_r', 0.05, 0.4); press('hit_r', 0.05, 0.6); snap('offtap')
ramp(2.4); run(5.5); snap('both'); clock(0); run(1.0); snap('cvonly'); ramp(0); run(1.0); snap('none')
out('sy_x')

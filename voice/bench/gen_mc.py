from g import *
# mc1: letters on every effect, effects switched from the ports and from the feet
for k, s in enumerate('mc_double mc_harmony mc_pitch mc_grid mc_mod mc_delay mc_reverb mc_fx'.split()): st(s, k + 1)
boot(1, 2.5)
for s in 'doubler_on harm_on pitch_on grille_on mod_on delay_on reverb_on'.split(): st(s, 0); run(0.2)
st('fx', 0); run(0.3); st('fx', 1); run(0.3); st('fx_2', 0); run(0.3)
for k in range(8): press('validate'); press('nav')
st('mc_ch', 3); run(0.2); st('mc_test', 1); run(0.2); st('mc_reverb', 0); run(0.2); st('mc_reverb', 9); run(0.2)
st('program', 12); run(1.0); st('program', 30); run(1.0); st('program', 0); run(1.0)
out('mc1')
# mc2: nothing assigned but fx, programs
st('mc_fx', 5); boot(2, 2.5); st('program', 5); run(1); st('fx', 0); run(0.5); st('program', 44); run(1)
out('mc2')

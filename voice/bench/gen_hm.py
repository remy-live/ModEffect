from g import *
ALL = [l.split()[1] for l in open('r21.txt') if int(l.split()[0]) < 129]
def addr_all(): addr(*ALL)
# hm1: everything addressed, no screen; every switch flipped, a few sounds, mute, ab, tap, save
addr_all(); run(2.5)
for s in 'gate_on comp_on de_ess_on eq_on drive_on pitch_on harm_on doubler_on mod_on feedback_on delay_on reverb_on grille_on'.split(): st(s, 0); run(0.15); st(s, 1); run(0.15)
for s in 'lock_gate lock_comp lock_de_ess lock_eq lock_drive lock_pitch lock_harm lock_doubler lock_mod lock_feedback lock_delay lock_reverb lock_grille use_eq use_grille use_drive use_double use_mod use_delay use_reverb'.split(): st(s, 1 - (1 if s.startswith('use') else 0)); run(0.15); st(s, (1 if s.startswith('use') else 0)); run(0.15)
st('mute', 1); run(0.3); st('mute', 0); run(0.3)
press('ab'); press('ab'); press('tap', 0.05, 0.45); press('tap'); st('fx', 0); run(0.3); st('fx', 1); run(0.3)
st('gate', -40); run(1.2); st('output', -3); st('comp', 80); st('pitch', 3); st('voices', 4); st('spread', 20); st('feedback', 40); st('harm_1', 7); st('harm_2', -3); st('harm_mix', 50); st('de_ess_freq', 7000); st('delay_time', 250); run(1.5)
out('hm1')
# hm2: everything addressed; programs, user slots, save, next_user, browse, favourites, cycle, slot_name, the name encoders
addr_all(); run(2.5)
st('program', 3); run(1.2); st('program', 40); run(1.2); st('user_slot', 2); run(0.3); press('save', 0.08, 1.0); st('program', 0); run(0.6)
press('next_user'); press('next_user'); st('user_slot', 4); run(0.2); press('save', 0.08, 1.0)
press('next_user'); press('fav_browse'); press('fav_browse'); hold('fav_browse', 0.8, 0.6); press('fav_1'); press('fav_4'); press('fav_3')
st('cycle', 2); run(0.3); press('next_user'); press('next_user'); st('slot_name', 5); run(0.5); st('slot_name', 0); run(0.3)
turn('enc_slot', 3); turn('enc_param', 4); turn('enc_value', 5); turn('enc_param', -2); turn('enc_value', -8); run(3.0)
out('hm2')
# hm3: everything addressed; the foot cycle and its encoders, tap on the delay, no screen
addr_all(); run(2.5)
for k in range(7):
    turn('fx_enc1', 2); turn('fx_enc2', 3); turn('fx_enc3', -4); press('validate'); press('nav')
for k in range(5): press('nav')
hold('validate', 0.9, 0.5); press('validate', 0.05, 0.4); press('validate', 0.05, 0.4); press('validate'); run(4.0); hold('nav', 0.9, 0.5); press('nav'); run(1)
out('hm3')

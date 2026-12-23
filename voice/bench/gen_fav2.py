from g import *
# fv2: favourites with names, an empty named slot, PLAYING, SAVE into the named slot, the walk both ways, EXIT, the timeout
boot(2)
st('program', 20); run(0.5); hold('next_user', 1.0, 0.3); turn('enc_slot', 1); press('next_user', 0.08, 2.4)      # saved to U2
st('program', 41); run(0.5); hold('next_user', 1.0, 0.3); turn('enc_slot', 3); press('next_user', 0.08, 2.4)      # saved to U6? (pick moves from the slot in force)
st('program', 0); run(0.5); st('user_slot', 4); run(0.2)
turn('enc_slot', 1); turn('enc_param', 1); turn('enc_param', 3); turn('enc_slot', 1); turn('enc_param', 5); press('next_user', 0.08, 2.4); snap('named')   # a name typed for U4, nothing saved in it
hide(2); show(1); run(0.5); snap('p1')
hold('nav', 2.2, 0.3); snap('open'); press('nav'); snap('n1'); press('nav'); snap('n2'); press('nav'); snap('n3'); hold('nav', 1.0, 0.3); snap('back1'); hold('nav', 1.0, 0.3); snap('back2')
st('nav', 1); run(0.5); snap('nh05'); run(0.5); snap('nh10'); run(1.2); snap('nh22'); st('nav', 0); run(0.3); snap('closed')
hold('nav', 2.2, 0.3); press('nav'); snap('on_empty'); st('validate', 1); run(0.1); snap('vdown'); st('validate', 0); run(0.3); snap('saved'); run(2.5); snap('saved2')
hold('nav', 2.2, 0.3); snap('open2'); press('validate'); snap('go'); hold('nav', 2.2, 0.3); snap('open3'); run(6); snap('w6'); run(5.5); snap('w11'); run(1.0); snap('w12')
out('fv2')

from g import *
# fv1: page 1; three favourites saved from three sounds (ports), then NAV held 2 s and the walk
boot(1)
for u, p in ((1, 12), (3, 30), (4, 55)):
    st('program', p); run(0.6); st('user_slot', u); run(0.2); press('save', 0.08, 2.6)
st('program', 0); run(0.6); snap('a0')
st('nav', 1); run(0.5); snap('h05'); run(0.5); snap('h10'); run(0.4); snap('h14'); run(0.5); snap('h19'); run(0.3); snap('h22'); st('nav', 0); run(0.4); snap('rel')
press('nav'); snap('n1'); press('nav'); snap('n2'); press('validate'); snap('v1'); press('validate'); snap('v2'); press('nav'); snap('n3')
turn('fx_enc1', 1); snap('e1'); turn('fx_enc2', 1); snap('e2'); turn('fx_enc3', 1); snap('e3')
hold('validate', 1.2, 0.4); snap('vh'); hold('nav', 1.2, 0.4); snap('nh'); run(5); snap('w5'); run(8); snap('w13'); press('nav'); snap('after')
out('fv1')

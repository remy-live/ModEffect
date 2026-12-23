from g import *
boot(2)
for u, p in ((2, 14), (5, 33), (6, 61)):
    st('program', p); run(0.5); st('user_slot', u); run(0.2); press('save', 0.08, 2.4)
st('web_slot', 5); st('web_char', ord('Z')); st('web_strobe', 7); run(0.3); snap('saved'); run(0.5)
out('dk_save')
boot(2); snap('boot'); press('next_user'); snap('u1'); press('next_user'); snap('u2'); press('next_user'); snap('u3'); hide(2); show(1); run(0.4); hold('nav', 2.2, 0.3); snap('favs')
out('dk_load')

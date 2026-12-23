from g import *
boot(2)
for u, p in ((1, 7), (3, 22), (4, 50)):
    st('program', p); run(0.5); st('user_slot', u); run(0.2); press('save', 0.08, 2.4)
st('web_slot', 3); st('web_char', ord('Q')); st('web_strobe', 9); run(0.3)
W('save st.txt'); run(0.2)
out('st_save')
boot(2); W('load st_in.txt'); run(0.5); snap('loaded'); press('next_user'); snap('u1'); press('next_user'); snap('u2'); hide(2); show(1); run(0.4); hold('nav', 2.2, 0.3); snap('favs'); W('save st2.txt')
out('st_load')

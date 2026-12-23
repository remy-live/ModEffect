from g import *
# fv3: a slot named from the web page and never filled: EMPTY in the list, SAVE on switch 2; a slot emptied from the web
def web(slot, text):
    global K
    st('web_slot', slot)
    for ch in text:
        K += 1; st('web_char', ch if isinstance(ch, int) else ord(ch)); st('web_strobe', K % 200); run(0.05)
K = 0
boot(1)
web(3, 'solo'); web(5, 'Chorus x'); run(0.3)
hold('nav', 2.2, 0.3); snap('open'); press('nav'); snap('n1'); press('nav'); snap('n2'); st('nav', 1); run(2.3); snap('exit_held'); st('nav', 0); run(0.3); snap('exit')
st('program', 9); run(0.5); hold('nav', 2.2, 0.3); st('validate', 1); run(0.1); snap('save_down'); st('validate', 0); run(0.4); snap('saved'); run(2.4); snap('after')
hold('nav', 2.2, 0.3); snap('open2'); press('nav'); press('validate'); snap('save5'); run(2.5)
web(3, [2]); run(0.2); hold('nav', 2.2, 0.3); snap('open3'); hold('nav', 0.9, 0.3); snap('back'); web(5, [1]); run(0.2); snap('unnamed'); web(5, [2]); run(0.2); snap('emptied'); press('nav'); snap('n_after'); run(2.5); snap('end')
out('fv3')

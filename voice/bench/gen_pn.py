from g import *
def name(base, text):
    for i in range(16): st('%s_%d' % (base, i), ord(text[i]) if i < len(text) else 0)
# pn1: names on both pages, shown when the page appears
name('pn1', 'VOICE FX'); name('pn2', 'SOUNDS'); st('pn_show', 1)
addr(*FEET1, *ENC1, *FEET2, *ENC2); run(2.5)
show(1); 
for k in range(16): run(0.1); snap('a%02d' % k)
hide(1); run(0.3); show(2)
for k in range(14): run(0.1); snap('b%02d' % k)
name('pn2', 'LEAD VOCAL 12345'); 
for k in range(14): run(0.1); snap('c%02d' % k)
hide(2); run(0.2); show(1); run(0.3); snap('d0'); press('nav', 0.08, 0.1); snap('d1'); run(0.5); snap('d2'); run(0.5); snap('d3')
st('pn_show', 0); run(0.3); hide(1); run(0.2); show(1); run(0.3); snap('e0'); st('pn_show', 1); run(0.1); snap('e1'); run(0.6); snap('e2'); run(0.6); snap('e3')
name('pn1', ''); run(0.2); hide(1); run(0.2); show(1); run(0.3); snap('f0')
show(2); run(0.3); snap('g0'); run(1.0); snap('g1')
out('pn1')
# pn2: the names with "show" off, turned on and off while a tab is up
addr(*FEET1, *ENC1, *FEET2, *ENC2); run(2.5); show(1); run(0.5); snap('a')
name('pn1', 'AB'); run(0.1); snap('b'); run(0.3); snap('c'); st('pn_show', 1); name('pn1', 'ABC'); run(0.1); snap('d'); st('pn_show', 0); run(0.1); snap('e'); run(1.2); snap('f')
st('pn_show', 1); run(0.2); snap('g'); hide(1); show(2); run(0.2); snap('h'); st('pn_show', 0); run(0.1); snap('i'); name('pn2', 'ZZ'); st('pn_show', 1); run(0.1); snap('j'); run(1.1); snap('k')
out('pn2')

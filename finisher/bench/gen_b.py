"""gen_b.py : a2 - the text screen of the firmware (no drawn screen): NAV walks the ring of settings and its three pages, ADJUST sets, STORE keeps a favourite"""
from g import *
addr('nav', 'adjust', 'store', 'sw1', 'sw2', 'enc1', 'enc2', 'enc3'); run(2.5)
for k in range(20):
    turn('nav', 1, 0.25); turn('adjust', 1, 0.2); turn('adjust', -2, 0.2); turn('adjust', 3, 0.2)
turn('nav', -4, 0.3); turn('adjust', 9, 0.3)
st('fav', 3); run(0.3); st('store', 1); run(0.1); st('store', 0); run(3.5); st('bass', 4); run(1.2); st('fav', 1); run(0.5); st('fav', 3); run(1.2)
st('input', 1); run(0.5); turn('nav', 3, 0.3); turn('adjust', 2, 0.3); st('preset', 4); run(1.0); st('preset', 0); run(1.0)
press('sw1', 0.08, 0.5); press('sw2', 0.08, 0.5); turn('enc1', 2, 0.3); turn('enc2', 2, 0.3); turn('enc3', 3, 0.3); press('sw1', 0.08, 0.5); turn('enc1', 2, 0.3); turn('enc2', 2, 0.3); turn('enc3', 3, 0.3); press('sw2', 0.08, 0.5)
out('a2')

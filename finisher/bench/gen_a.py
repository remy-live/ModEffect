"""gen_a.py : a1 - Finisher as it starts, both inputs fed, then presets and a few settings on each channel (no screen)"""
from g import *
run(3.0)
for p in (1, 2, 5, 7, 9): st('preset', p); run(1.5)
st('input', 1); run(0.3)
for p in (3, 6, 8): st('preset', p); run(1.5)
st('bass', 6); st('treble2', -4); st('magic', 80); st('comp2', 70); run(2.0)
st('match', 1); run(1.0); st('match', 0); st('bypass', 1); run(1.0); st('bypass', 0); run(1.0)
out('a1')

"""gen_r.py : r1 - the sound of the six routings and of the four levels (no control addressed, no screen)"""
from g import *
run(1.0)
for r in (1, 2, 3, 4, 5, 0):
    st('route', r); run(1.2)
    st('in1_gain', -6); run(0.4); st('in2_gain', 7.5); run(0.4); st('out1_gain', -12); run(0.4); st('out2_gain', 3); run(0.6)
    st('bypass', 1); run(0.5); st('bypass', 0); run(0.5); st('match', 1); run(0.6); st('match', 0); run(0.4)
    st('in1_gain', 12); st('out1_gain', 6); run(0.6); st('preset', r); run(0.8)
    st('in1_gain', 0); st('in2_gain', 0); st('out1_gain', 0); st('out2_gain', 0); run(0.6)
out('r1')

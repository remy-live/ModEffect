"""gen_alone.py : sy_a - the looper's clock ceases without a stop (TRIO goes on alone), every control assigned, no screen"""
from g import *
addr(*[l.split()[1] for l in open('r47.txt') if int(l.split()[0]) < 170]); run(2.2); st('mode', 2); run(0.5)
W('clock 100'); run(1.5); press('hit_r', 0.05, 1.0); W('clock -1'); run(2.5); press('hit_l', 0.05, 0.5)
W('ramp 2.4'); run(5.5); press('hit_r', 0.05, 1.0); W('ramp 0'); run(2.0)
out('sy_a')

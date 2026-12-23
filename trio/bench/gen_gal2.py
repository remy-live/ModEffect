"""gen_gal2.py : gal_j - every instrument on both halves of the pair page (to check the drawings against the solo page)"""
from g import *
boot(); st('mode', 0); run(0.5)
hold('hit_r', 1.6, 1.2)      # choose
for i in range(16):
    snap('p%02d' % i); press('hit_l', 0.08, 0.3); press('hit_r', 0.08, 0.3)
out('gal_j')

from g import *
def seq(m, nm, body):
    addr('hit_l', 'hit_r'); run(2.2); st('mode', m); run(0.4); body(); run(1); out(nm)
def percu():
    hold('hit_r', 1.6, 0.5); press('hit_l'); press('hit_l'); press('hit_r'); press('hit_r'); press('hit_r'); press('hit_l'); hold('hit_l', 1.6, 0.5)
    hold('hit_r', 1.6, 0.5); press('hit_l'); press('hit_r'); press('hit_l'); press('hit_r'); hold('hit_l', 1.6, 0.5); hold('hit_r', 1.6, 0.5); press('hit_l'); press('hit_r')
    hold('hit_r', 3.2, 0.6); press('hit_l'); press('hit_r'); hold('hit_r', 5.5, 0.5); press('hit_r')
seq(0, 'sel0', percu)
def player():
    press('hit_r', 0.05, 0.3); press('hit_r', 0.05, 0.5); press('hit_l'); run(1.0)
    hold('hit_r', 1.6, 0.5); press('hit_l'); press('hit_l'); press('hit_r'); press('hit_l'); press('hit_r'); run(0.5)
    press('hit_l'); press('hit_r'); press('hit_l'); press('hit_r'); hold('hit_l', 1.6, 0.5); hold('hit_r', 1.6, 0.5); press('hit_l'); press('hit_r'); hold('hit_r', 1.6, 0.5); hold('hit_r', 3.2, 0.5); press('hit_r')
seq(2, 'sel2', player)
def sq():
    press('hit_r', 0.05, 0.3); press('hit_r', 0.05, 0.5); press('hit_l'); press('hit_l'); run(1.5); press('hit_l'); press('hit_r'); press('hit_l'); run(2)
    hold('hit_r', 1.6, 0.5); press('hit_l'); press('hit_r'); press('hit_r'); run(0.5); hold('hit_l', 1.6, 0.5); press('hit_l'); hold('hit_r', 1.6, 0.5); press('hit_l'); hold('hit_l', 1.6, 0.5); hold('hit_r', 3.2, 0.5)
seq(1, 'sel1', sq)

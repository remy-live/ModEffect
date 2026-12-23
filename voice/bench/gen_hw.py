from g import *
ALL = [l.split()[1] for l in open('r21.txt') if int(l.split()[0]) < 129]
addr(*ALL); show(2); run(2.5); st('feedback', 80); run(0.5)
for f in (1250, 2300, 3100):
    W('tone %d 0.25' % f); run(2.0); snap('t%d' % f)
W('tone 0 0'); run(3.0); snap('quiet'); turn('enc_slot', 14); snap('howl_row'); W('tone 800 0.3'); run(2.5); snap('howl2'); st('feedback_on', 0); run(1.0); snap('off')
out('hw1')

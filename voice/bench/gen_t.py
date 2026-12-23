from g import *
ALL = [l.split()[1] for l in open('r21.txt') if int(l.split()[0]) < 129]
addr(*ALL); run(2.5)
for d in (0.3, 0.6, 0.7, 0.76, 0.79, 0.80, 0.81, 0.84, 1.0, 2.0, 3.5, 6.0): hold('nav', d, 0.7)
out('t2')

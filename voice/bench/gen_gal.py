from g import *
# gal1: page 1, the seven effects, validate on each
boot(1); snap()
for k in range(8): press('nav'); snap(); press('validate'); snap()
out('gal1')
# gal2: page 1, encoder 1 walks the rows of each effect
boot(1)
for k in range(7):
    for r in range(7): turn('fx_enc1', 1); snap()
    press('nav')
out('gal2')
# gal3: page 2, encoder 1 walks all rows
boot(2); snap()
for r in range(24): turn('enc_slot', 1); snap()
out('gal3')

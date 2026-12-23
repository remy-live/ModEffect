"""gen_gal.py : galleries of the screen - gal_i (the 16 instruments), gal_p (PERCU and its pair), gal_q (SEQ), gal_r (RHYTHMS), gal_f (FAVS), gal_s (settings list), gal_h (holds)"""
from g import *
def start(m):
    boot(); st('mode', m); run(0.5)
def held(sym, at, name, total, after=0.4):
    """press, snapshots at the given times, release"""
    st(sym, 1); t = 0
    for k, a in enumerate(at): run(a - t); t = a; snap('%s%d' % (name, k))
    run(total - t); st(sym, 0); run(0.05); snap(name + 'r'); run(after)
# the 16 instruments
start(0); snap('boot')
for i in range(16): st('snd_l', i); run(0.25); snap('i%02d' % i)
out('gal_i')
# PERCU : hit, next sound, pair, choose, lock, solo
start(0); press('hit_l', 0.08, 0.02); snap('hit'); run(1.0); snap('rest'); press('hit_r', 0.08, 0.02); snap('nx'); run(1.0)
held('hit_r', [0.1, 0.5, 1.2, 1.6, 2.8], 'ph', 2.0); run(1.0); snap('sel'); press('hit_l', 0.08, 0.05); snap('sell'); press('hit_r', 0.08, 0.05); snap('selr'); run(1)
held('hit_l', [0.5, 1.4, 1.6], 'lk', 1.8); run(1.0); snap('pair'); press('hit_r', 0.08, 0.05); snap('pairr'); run(1)
held('hit_r', [1.6], 'ch', 1.8); run(1.0); snap('sel2')
held('hit_r', [1.6], 'lk2', 1.8); run(1.0); snap('pair2')
held('hit_l', [1.6], 'solo', 1.8); run(1.0); snap('solo2')
held('hit_r', [1.6], 'pl', 1.8); run(1.0); snap('lockedpair')
held('hit_r', [3.1, 4.9, 5.2], 'md', 5.5); run(1.0); snap('after5')
held('hit_r', [3.2], 'mo', 3.4); run(1.0); snap('seq')
out('gal_p')
# SEQ : tempo by tap, first hits, running, sound change, transport, save, play, clear
start(1); snap('idle'); press('hit_r', 0.05, 0.4); snap('tap1'); press('hit_r', 0.05, 0.1); snap('tap2'); run(0.6); snap('ready')
press('hit_l', 0.05, 0.05); snap('h1'); run(0.6); snap('run1'); press('hit_l', 0.05, 0.3); press('hit_r', 0.05, 0.05); snap('snd'); run(0.4); press('hit_l', 0.05, 0.2); press('hit_l', 0.05, 0.6); snap('run2'); run(1.3); snap('run3')
held('hit_l', [1.0, 1.6], 'un', 1.8); run(0.8); snap('undone'); held('hit_l', [1.6], 're', 1.8); run(0.8); snap('redone')
held('hit_r', [0.6, 1.6], 'tr', 1.8); run(0.8); snap('transp'); press('hit_r', 0.05, 0.05); snap('sv1'); run(0.5); press('hit_r', 0.05, 0.05); snap('sv2'); run(1.0); snap('saved')
press('hit_l', 0.05, 0.05); snap('stop'); run(1.0); snap('stopped'); press('hit_l', 0.05, 0.3); snap('play'); press('hit_l', 0.05, 0.3)
held('hit_l', [1.6], 'clr', 1.8); run(1.0); snap('cleared'); held('hit_r', [1.6], 'ed', 1.8); run(1.0); snap('edit')
out('gal_q')
# RHYTHMS : tap, run, style +1, pair choose, pair, end
start(2); snap('idle'); press('hit_r', 0.05, 0.4); snap('tap1'); press('hit_r', 0.05, 0.05); snap('go'); run(0.7); snap('run'); run(1.1); snap('run2')
press('hit_r', 0.05, 0.05); snap('st1'); run(0.9); snap('st1b'); press('hit_l', 0.05, 0.05); snap('stop'); run(0.9); snap('stopped'); press('hit_l', 0.05, 0.5); snap('start')
held('hit_r', [1.6], 'pc', 1.8); run(0.9); snap('choose1'); press('hit_l', 0.05, 0.3); snap('br'); press('hit_r', 0.05, 0.05); snap('ch2'); run(0.9); snap('choose2'); press('hit_l', 0.05, 0.3); press('hit_r', 0.05, 0.05); snap('pr'); run(0.9); snap('pair')
press('hit_r', 0.05, 0.05); snap('b'); run(0.9); snap('pairb'); press('hit_l', 0.05, 0.05); snap('a'); run(0.9); snap('paira'); held('hit_r', [1.6], 'en', 1.8); run(0.9); snap('styles')
st('acc_on', 1); run(0.5); snap('chords'); run(1.2); snap('chords2'); st('sync', 1); run(0.5); snap('sync')
out('gal_r')
# FAVS : empty, then one saved from SEQ
start(3); snap('empty'); press('hit_r', 0.05, 0.3); snap('emptyr'); held('hit_r', [1.6], 'nn', 1.8); run(0.9); snap('none')
st('mode', 1); run(0.5); press('hit_r', 0.05, 0.4); press('hit_r', 0.05, 0.4); press('hit_l', 0.05, 0.4); press('hit_l', 0.05, 0.9); held('hit_r', [], 'x', 1.7, 0.5); press('hit_r', 0.05, 0.3); press('hit_r', 0.05, 0.5)
st('fav_slot', 3); run(0.3); press('hit_r', 0.05, 0.3); press('hit_r', 0.05, 0.9); snap('seqsaved')
st('mode', 3); run(2.5); snap('favs'); run(0.6); snap('favs2'); press('hit_r', 0.05, 0.05); snap('next'); run(0.9); snap('nextb'); press('hit_l', 0.05, 0.6); snap('stopped'); press('hit_r', 0.05, 0.4); press('hit_r', 0.05, 0.4); snap('tap')
held('hit_r', [1.6], 'pc', 1.8); run(0.9); snap('choose')
out('gal_f')
# settings list : enc1 walks the 25 settings, enc2 sets, enc3 tempo
start(0); turn('enc3', 2); snap('e3'); run(2.0); snap('e3b')
for k in range(26): turn('enc1', 1, 0.2); snap('n%02d' % k)
run(3.0); snap('rest'); run(6.0); snap('rest2')
turn('enc1', -3, 0.2); snap('back'); turn('enc2', 2, 0.1); snap('val'); turn('enc2', -1, 0.1); snap('val2'); run(4); snap('after')
out('gal_s')

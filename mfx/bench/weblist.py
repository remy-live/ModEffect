"""weblist.py run t : the draw list the web page holds at time t (rebuilt from the 32 mirror outputs), reference and new, and where they differ"""
import sys, numpy as np
run, T = sys.argv[1], float(sys.argv[2])
outs = [l.split()[4] for l in open('p77n.txt') if l.split()[1] == 'c' and l.split()[2] == 'o']
c0 = outs.index('scr00')
def lst(w):
    a = np.fromfile('out/%s/o_%s.cv' % (run, w), dtype=np.float32).reshape(-1, len(outs))[:int(T * 48000 / 128), c0:c0 + 32]
    L = [0] * 1024
    for row in a:
        for k, v in enumerate(row):
            v = int(v)
            if v > 0: L[k + ((v - 1) >> 8) * 32] = (v - 1) & 255
    return L
A, B = lst('ref'), lst('new'); n = A[0] + 256 * A[1]
print('ref n=%d new n=%d' % (n, B[0] + 256 * B[1]), 'header', A[:4], B[:4])
d = [i for i in range(4, 4 + n) if A[i] != B[i]]
print('differ at', d[:20])
if d: i = d[0]; print('ref', A[max(4, i - 12):i + 18]); print('new', B[max(4, i - 12):i + 18])

"""fine.py script t0 t1 [step] : the same script with a snapshot every `step` seconds (0.016) between t0 and t1 -> f_<script>"""
import sys
src, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]); step = float(sys.argv[4]) if len(sys.argv) > 4 else 0.016
t = 0.0; out = []; k = 0
for l in open(src):
    p = l.split()
    if not p or p[0] == 'snap': continue
    if p[0] != 'run': out.append(l.strip()); continue
    d = float(p[1])
    while d > 1e-9:
        if t0 - 1e-9 <= t < t1:
            c = min(step, d); out.append('run %g' % c); k += 1; out.append('snap f%04d_%d' % (k, round((t + c) * 1000)))
        else:
            c = min(d, t0 - t) if t < t0 else d
            out.append('run %g' % c)
        t += c; d -= c
open('f_' + src, 'w').write('\n'.join(out) + '\n')

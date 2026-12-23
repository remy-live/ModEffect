"""mkports77.py ttl out : the ports of a descriptor, one a line - index symbol in|out kind min max default properties (T toggled, I integer, E enumeration, G trigger)"""
import re, sys
if len(sys.argv) != 3 or sys.argv[2].endswith('.ttl'): sys.exit('usage: mkports77.py one.ttl out.txt (the output is never a .ttl)')
t = open(sys.argv[1]).read(); ports = []
for blk in re.split(r'\]\s*[,;.]\s*\[|lv2:port\s*\[', t):
    m = re.search(r'lv2:index\s+(\d+)', blk)
    if not m: continue
    g = lambda k: (re.search(r'lv2:%s\s+([-\d.e]+)' % k, blk) or [None, '-'])[1]
    kind = 'audio' if 'AudioPort' in blk else 'atom' if 'AtomPort' in blk else 'cv' if 'CVPort' in blk else 'ctl'
    prop = ''.join(c for c, k in (('T', 'toggled'), ('I', 'integer'), ('E', 'enumeration'), ('G', 'trigger')) if k in blk) or '-'
    ports.append((int(m.group(1)), re.search(r'lv2:symbol\s+"([^"]+)"', blk).group(1), 'in' if 'lv2:InputPort' in blk else 'out', kind, g('minimum'), g('maximum'), g('default'), prop))
ports.sort()
open(sys.argv[2], 'w').write(''.join(' '.join(str(x) for x in p) + '\n' for p in ports))

#!/usr/bin/env python3
"""layout.py : offsets of every member of Mfx in the current sources (aarch64), one per line"""
import re, subprocess, os
src = open('../work/src/mfx.c').read()
j = src.index('} Mfx;'); i = src.rindex('typedef struct Mfx', 0, j)
body = src[i:j]
body = re.sub(r'/\*.*?\*/', '', body, flags=re.S)
body = re.sub(r'#if.*?#endif', lambda m: m.group(0), body, flags=re.S)
names = []
for stmt in body.split(';'):
    stmt = stmt.strip()
    if not stmt or stmt.startswith('typedef'): continue
    stmt = re.sub(r'^#\w+.*$', '', stmt, flags=re.M).strip()
    if not stmt: continue
    decl = stmt.split(None, 1)
    for part in re.split(r',(?![^\[]*\])', stmt):
        m = re.search(r'([A-Za-z_]\w*)\s*(\[[^\]]*\])*\s*$', part.strip())
        if m: names.append(m.group(1))
seen = []; [seen.append(n) for n in names if n not in seen and not n.isupper()]
prog = '#include <stddef.h>\n#include "/home/claude/mfxr/work/src/mfx.c"\n#include <stdio.h>\nint main(void){\n' + ''.join(
    '#ifdef __GNUC__\n printf("%%6zu %%6zu %s\\n", offsetof(Mfx,%s), sizeof(((Mfx*)0)->%s));\n#endif\n' % (n, n, n) for n in seen) + ' printf("%6zu total\\n", sizeof(Mfx)); return 0; }\n'
open('/tmp/lay.c', 'w').write(prog)
r = subprocess.run('aarch64-linux-gnu-gcc -std=gnu99 -w -I../work/src -DMFX_SCREEN_ED -o /tmp/lay /tmp/lay.c ../work/src/tuner_core.c ../work/src/tuner_screen.c -lm 2>&1 | grep error | head -5', shell=True, capture_output=True, text=True)
print(r.stdout, end='')
print(subprocess.run('qemu-aarch64 -L /usr/aarch64-linux-gnu /tmp/lay | sort -n', shell=True, capture_output=True, text=True).stdout, end='')

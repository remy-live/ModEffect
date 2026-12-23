#!/usr/bin/env python3
"""unifdef.py SYMBOL file... : rewrite the files as if SYMBOL were always defined
   (#ifdef SYMBOL keeps its first branch, #ifndef SYMBOL its #else); other conditionals are left alone."""
import sys, re
sym = sys.argv[1]
for path in sys.argv[2:]:
    out = []; stack = []          # per open conditional: None = not ours, else [keeping_now]
    for line in open(path).read().split('\n'):
        s = line.strip()
        m = re.match(r'#\s*(ifdef|ifndef)\s+(\w+)', s)
        if m:
            stack.append([m.group(1) == 'ifdef'] if m.group(2) == sym else None)
            if stack[-1] is None and all(f is None or f[0] for f in stack): out.append(line)
            continue
        if re.match(r'#\s*if\b', s):
            stack.append(None)
            if all(f is None or f[0] for f in stack): out.append(line)
            continue
        if re.match(r'#\s*else\b', s) and stack and stack[-1] is not None:
            stack[-1][0] = not stack[-1][0]; continue
        if re.match(r'#\s*endif\b', s) and stack:
            f = stack.pop()
            if f is None and all(g is None or g[0] for g in stack): out.append(line)
            continue
        if all(f is None or f[0] for f in stack): out.append(line)
    open(path, 'w').write('\n'.join(out))

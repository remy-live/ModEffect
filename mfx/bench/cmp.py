import numpy as np, glob, os, sys, re
FLT=sys.argv[1] if len(sys.argv)>1 else ''
a=np.fromfile('o_new.raw',dtype=np.float32); b=np.fromfile('o_ref.raw',dtype=np.float32)
n=min(len(a),len(b)); d=np.abs(a[:n]-b[:n])
s="audio max diff %.2e"%(d.max() if n else -1)
if (d.max() if n else -1)>1e-6: s+=" first at %.3f s (%.1f%% samples differ)"%(np.argmax(d>1e-6)/2/48000, 100*(d>1e-6).mean())
print(s)
tot=0; bad=[]
for f in sorted(glob.glob('o_ref.*.pbm')):
    if FLT and not re.search(FLT,f): continue
    g=f.replace('o_ref','o_new')
    B=open(f).read().split('\n')[2:]; A=open(g).read().split('\n')[2:] if os.path.exists(g) else ['']*len(B)
    diff=sum(1 for ra,rb in zip(A,B) for x,y in zip(ra.ljust(len(rb),'0'),rb) if x!=y); tot+=1
    if diff: bad.append((os.path.basename(f)[6:-4],diff))
print("screens %d, differing %d:"%(tot,len(bad)), bad[:12])
A=open('o_new.hmi').read().split('\n'); B=open('o_ref.hmi').read().split('\n')
import difflib
dl=[l for l in difflib.unified_diff(A,B,lineterm='',n=0) if l[:1] in '+-' and l[:3] not in ('+++','---')]
print("hmi lines new %d ref %d, diff lines %d"%(len(A),len(B),len(dl)), dl[:6])

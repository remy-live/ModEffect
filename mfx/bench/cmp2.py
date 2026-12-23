import numpy as np, glob, os, sys, re
FLT=sys.argv[1] if len(sys.argv)>1 else ''
a=np.fromfile('o_new.raw',dtype=np.float32); b=np.fromfile('o_ref.raw',dtype=np.float32)
n=min(len(a),len(b)); d=np.abs(a[:n]-b[:n])
s="audio max diff %.2e"%(d.max() if n else -1)
if (d.max() if n else -1)>1e-6: s+=" first at %.3f s (%.1f%% samples differ)"%(np.argmax(d>1e-6)/48000, 100*(d>1e-6).mean())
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

if os.path.exists('d_ref.txt'):
    R=open('d_ref.txt').read().split('\n'); N=open('d_new.txt').read().split('\n')
    dd=[l for l in difflib.unified_diff(N,R,lineterm='',n=0) if l[:1] in '+-' and l[:3] not in ('+++','---')]
    print("sends ref %d new %d %s"%(len(R)-1,len(N)-1,'identical' if not dd else 'DIFFERENT '+str(dd[:4])))
# the control outputs, block by block (meters, states, the names echoed to the web page, counters)
pf=os.path.join(os.path.dirname(os.path.abspath(__file__)), open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'.pn')).read().strip())
outs=[l.split()[4] for l in open(pf) if l.split()[1]=='c' and l.split()[2]=='o']
ca=np.fromfile('o_new.cv',dtype=np.float32); cb=np.fromfile('o_ref.cv',dtype=np.float32)
if len(ca)==len(cb) and len(ca)%len(outs)==0:
    ca=ca.reshape(-1,len(outs)); cb=cb.reshape(-1,len(outs)); dv=np.abs(ca-cb).max(axis=0) if len(ca) else np.zeros(len(outs))
    worst=[(s,float(x)) for s,x in zip(outs,dv) if x>1e-4 and s not in ('cpu_us',)]   # cpu_us is a measure of time: never the same twice
    print("outputs %d x %d blocks %s"%(len(outs),len(ca),'identical' if not worst else 'DIFFERENT '+str(worst[:6])))
else: print("outputs: sizes differ (%d, %d)"%(len(ca),len(cb)))

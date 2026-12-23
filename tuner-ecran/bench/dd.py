"""dd.py run snap [y0 y1] : reference and new side by side as text, rows that differ marked"""
import sys
run,sn=sys.argv[1],sys.argv[2]; y0=int(sys.argv[3]) if len(sys.argv)>3 else 0; y1=int(sys.argv[4]) if len(sys.argv)>4 else 64
A=open('out/%s/o_ref.%s.pbm'%(run,sn)).read().split('\n')[2:66]; B=open('out/%s/o_new.%s.pbm'%(run,sn)).read().split('\n')[2:66]
t=lambda r:r.replace('0','.').replace('1','#')
for y in range(y0,y1):
    if A[y]!=B[y]: print('%2d R %s\n   N %s'%(y,t(A[y]),t(B[y])))

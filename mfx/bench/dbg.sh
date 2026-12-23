#!/bin/sh
# dbg.sh script : the reconstruction alone, built with a trace of its state (to stderr) each time it changes -
# back, back_enc, on_page2, tap, sel, scenes, pair, the page-2 request pending. The sources are not touched.
B="$(cd "$(dirname "$0")" && pwd)"; T=/tmp/mfx_dbg; rm -rf $T; mkdir -p $T; cp -r $B/../work/src $T/
python3 - $T/src/mfx.c <<'PY'
import sys
s=open(sys.argv[1]).read()
a="    *m->port[P_DL_TIME_OUT] = m->dl_time_target_ms;\n"
assert s.count(a)==1
s=s.replace(a,a+'''    { static int p[9]={-1,-1,-1,-1,-1,-1,-1,-1,-1}; int q[9]={m->back,m->back_enc,m->on_page2,m->tap_mode,m->sel,m->scn_open,m->pair_state,(int)(m->pending[P_PAGE2]!=0),m->tuner_on};
      if (memcmp(p,q,sizeof p)) { fprintf(stderr,"T %.3f back %d enc %d p2 %d tap %d sel %d scn %d pair %d pend %d tuner %d\\n",(double)m->now/m->fs,q[0],q[1],q[2],q[3],q[4],q[5],q[6],q[7],q[8]); memcpy(p,q,sizeof p); } }
''')
open(sys.argv[1],'w').write(s)
PY
aarch64-linux-gnu-gcc -std=c99 -O1 -fPIC -shared -w -I$T/src -o $T/dbg.so $T/src/mfx.c $T/src/tuner_core.c $T/src/tuner_screen.c -lm || exit 1
grep -v '^snap' $1 | qemu-aarch64 -L /usr/aarch64-linux-gnu $B/dbench2 $T/dbg.so $B/p77n.txt 223 $T/o 2>&1 | grep '^T'

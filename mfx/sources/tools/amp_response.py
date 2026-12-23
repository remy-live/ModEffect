#!/usr/bin/env python3
"""Measure the amp's response by sweeping it, and check it against what the
two amps are known for. No ear needed, and no formula taken on trust."""
import subprocess, os, math, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
C = r'''
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#define MFX_SWEEP 1
#include "sweep_shim.h"
#include "amp_block.h"
int main(int argc,char**argv){
  const double fs=48000; AmpBlock a; amp_init(&a,fs);
  int voice=atoi(argv[1]), cab=atoi(argv[2]);
  double bass=atof(argv[3]), mid=atof(argv[4]), treb=atof(argv[5]), pres=atof(argv[6]);
  amp_update(&a,voice,cab,0.0f,bass,mid,treb,pres,0.0f);   /* clean: measure the shape */
  const double F[]={60,80,110,160,250,400,600,900,1400,2200,3400,5000,7000,9000};
  for(int k=0;k<14;++k){ double f=F[k],ph=0,c=0,s=0; long n=0;
    for(long i=0;i<(long)(fs*0.35);++i){ float x=0.02f*(float)sin(ph); ph+=2*M_PI*f/fs;
      float y=amp_run(&a,x);
      if(i>(long)(fs*0.15)){ double t=2*M_PI*f*n/fs; c+=y*cos(t); s+=y*sin(t); ++n; } }
    double amp2=2*sqrt(c*c+s*s)/n; printf("%g %f\n", f, 20*log10(amp2/0.02+1e-12)); }
  return 0;}
'''
open('/tmp/ampsw.c','w').write(C)
# a tiny shim exposing the helpers amp_block.h needs, lifted from mfx.c
src = open(os.path.join(ROOT,'src/mfx.c')).read()
def grab(a,b):
    i = src.index(a); j = src.index(b, i); return src[i:j]
shim = "\n".join([
  grab("static inline float clampf","static inline float f_log2"),
  grab("static inline float f_log2","/* sin for x in"),
  grab("static inline float f_sin_pm_pi","/* 4-point Hermite"),
  grab("typedef struct { float b0","#define BW4_Q1"),
  grab("typedef struct { float a, x1, y1; } Hpf1;","/* parameter smoother"),
  grab("/* parameter smoother","/* --------------------------------------------------------- crossfade block"),
])
shim = shim
open("/tmp/sweep_shim.h","w").write("#ifndef SHIM_H\n#define SHIM_H\n"+shim+"\n#endif\n")
subprocess.check_call(['gcc','-O2','-fno-math-errno','-I/tmp','-I'+os.path.join(ROOT,'src'),
                       '-o','/tmp/ampsw','/tmp/ampsw.c','-lm'])
def sweep(v,c,b,m,t,p):
    out = subprocess.check_output(['/tmp/ampsw',str(v),str(c),str(b),str(m),str(t),str(p)]).decode()
    d = [tuple(map(float,l.split())) for l in out.strip().splitlines()]
    top = max(x[1] for x in d)
    return [(f, g-top) for f,g in d]
for name,v,c in (("FENDER 4x10",0,0),("MARSHALL 4x12",1,1)):
    print("\n== %s ==" % name)
    print("   Hz  ", "".join("%7d" % f for f,_ in sweep(v,c,.5,.5,.5,.4)))
    for lab,(b,m,t,p) in (("flat      ",(.5,.5,.5,.4)),
                          ("mid a fond",(.5,1.,.5,.4)),
                          ("mid a zero",(.5,0.,.5,.4)),
                          ("scooped   ",(.7,.2,.7,.6))):
        r = sweep(v,c,b,m,t,p)
        print(lab, "".join("%7.1f" % g for _,g in r))

/* level survey: RMS out/in for each block, no assertions */
#define main bench_main
#include "bench.c"
#undef main
static double rms_ms(double ms){ long n=(long)(ms*0.001*fs); double acc=0; long cnt=0;
  while(n>0){ uint32_t b=n>128?128:n; for(uint32_t i=0;i<b;++i){inbuf[i]=sig_amp*(float)sin(phase);phase+=2*M_PI*sig_hz/fs;}
  run(plug,b); for(uint32_t i=0;i<b;++i){acc+=outbuf[i]*outbuf[i];cnt++;} n-=b;} return sqrt(acc/cnt);}
int main(void){
  setup(48000); ctl[P_XFADE]=0;
  double in_rms = sig_amp/sqrt(2);
  printf("input rms %.4f (%.1f dBFS)\n", in_rms, 20*log10(in_rms));
  const char* nm[]={"drive","fuzz","chorus","delay","solo"};
  int amt[]={P_DRIVE,P_FUZZ,P_CH_MIX,P_DL_MIX,P_SOLO_LEVEL};
  for(int f=0;f<5;++f){ for(int t=0;t<2;++t){ if(f==0) ctl[P_DRIVE_TYPE]=t; else if(t) break;
    for(int a=0;a<3;++a){ float v=a*0.5f; if(f==4) v=a*6.0f; ctl[amt[f]]=v; ctl[FX_ON_PORT[f]]=1; rms_ms(600); double r=rms_ms(400);
      printf("%s%s amount %.1f : out %.4f  (%+.1f dB vs in)\n", nm[f], f==0?(t?"/LAMPE":"/CRUNCH"):"", v, r, 20*log10(r/in_rms));
      ctl[FX_ON_PORT[f]]=0; rms_ms(300);} } }
  teardown(); return 0; }

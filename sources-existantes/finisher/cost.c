#define _GNU_SOURCE
#include <stdio.h>
#include <time.h>
#include <math.h>
#include <lv2/core/lv2.h>
extern const LV2_Descriptor *lv2_descriptor(uint32_t);
static float ports[47], inb[256], outb[256], inb2[256], outb2[256];
int main(void){ const LV2_Descriptor *d=lv2_descriptor(0); LV2_Handle h=d->instantiate(d,48000,".",NULL);
 for(int i=2;i<47;i++) d->connect_port(h,i,&ports[i]); d->connect_port(h,0,inb); d->connect_port(h,1,outb); d->connect_port(h,26,inb2); d->connect_port(h,27,outb2); d->activate(h); ports[23]=1; ports[28]=1; for(int i=0;i<16;i++) ports[29+i]=ports[2+i<10?2+i:(i<11?13+i-8:i)];
 ports[5]=100;ports[6]=100;ports[7]=100;ports[13]=100;ports[14]=-60;ports[15]=900;ports[16]=50;ports[17]=110;ports[18]=3;ports[19]=50;ports[21]=-0.5f;ports[8]=40;ports[2]=3;ports[3]=-2;ports[4]=3;
 float ph=0; struct timespec a,b; clock_gettime(CLOCK_MONOTONIC,&a); int B=20000;
 for(int k=0;k<B;k++){ for(int i=0;i<256;i++){inb[i]=0.3f*sinf(ph);inb2[i]=0.3f*sinf(1.3f*ph);ph+=0.1f;} d->run(h,256);} clock_gettime(CLOCK_MONOTONIC,&b);
 double us=((b.tv_sec-a.tv_sec)*1e9+(b.tv_nsec-a.tv_nsec))/1e3/B; printf("%.1f us par bloc de 256 (x86 -O3), soit %.2f %% ici, ~%.0f %% estime sur Dwarf (x10)\n",us,us/5333*100,us/5333*1000); return 0;}

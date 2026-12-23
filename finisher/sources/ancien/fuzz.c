#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <lv2/core/lv2.h>
extern const LV2_Descriptor *lv2_descriptor(uint32_t);
static float ports[47], inb[1024], outb[1024], inb2[1024], outb2[1024];
static float rnd(float a, float b){ return a + (b-a)*(float)rand()/RAND_MAX; }
int main(void){ const LV2_Descriptor *d=lv2_descriptor(0); LV2_Handle h=d->instantiate(d,48000,".",NULL);
 for(int i=2;i<47;i++) d->connect_port(h,i,&ports[i]); d->connect_port(h,0,inb); d->connect_port(h,1,outb); d->connect_port(h,26,inb2); d->connect_port(h,27,outb2); d->activate(h); ports[23]=1; ports[28]=1;
 srand(1); float ph=0; int bad=0;
 for(int b=0;b<20000;b++){ uint32_t n = 16 + rand()%1000; float f=rnd(20,15000), a=rnd(0,1.5f);
  for(uint32_t i=0;i<n;i++){ inb[i]=a*sinf(ph); inb2[i]=0.7f*a*sinf(1.3f*ph); ph+=2*3.14159f*f/48000; }
  if(rand()%4==0){ int k=2+rand()%45; if(k==45||k==46){ ports[k]=rnd(0,1); goto done; } if(k==12||k==22||k==25||k==26||k==27)k=13; if(k>=29){ int m=k-29; float lo2[]={-12,-12,-12,0,0,0,20,0,200,-100,80,0,0,-12,-90,-6}, hi2[]={12,12,12,100,100,100,150,100,2500,100,250,12,100,12,-30,0}; ports[k]=rnd(lo2[m],hi2[m]); goto done; } if(k==23){ports[k]=(float)(1+rand()%8); goto done;} if(k==24){ports[k]=(float)(rand()%2); goto done;} if(k==28){ports[k]=(float)(1+rand()%2); goto done;} float lo[]={-12,-12,-12,0,0,0,20,-12,0,0,0,0,-90,200,-100,80,0,0,0,-6}, hi[]={12,12,12,100,100,100,150,12,1,9,0,100,-30,2500,100,250,12,100,1,0}; ports[k]=rnd(lo[k-2],hi[k-2]); if(k==10||k==11||k==20) ports[k]=(float)(int)(ports[k]+0.5f); done:; }
  d->run(h,n);
  if(ports[10]<0.5f) for(uint32_t i=0;i<n;i++) if(!(fabsf(outb[i])<=1.0001f && fabsf(outb2[i])<=1.0001f)){ if(bad==0){printf("bloc %d n=%u out=%g ports:",b,n,outb[i]); for(int k=2;k<23;k++)printf(" %g",ports[k]); printf("\n");} bad++; } }
 d->cleanup(h); printf("fuzz : %d echantillons hors [-1,1]\n", bad); return bad!=0; }

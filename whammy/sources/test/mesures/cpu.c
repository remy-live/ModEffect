#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <time.h>
#include <math.h>
#include <lv2/core/lv2.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
extern const LV2_Descriptor* lv2_descriptor(uint32_t);
int main(void){
    const LV2_Descriptor* d=lv2_descriptor(0);
    LV2_Handle h=d->instantiate(d,48000,".",NULL);
    float c[21]={0}; float in[128],out[128];
    d->connect_port(h,0,in); d->connect_port(h,1,out);
    for(int p=2;p<21;p++) d->connect_port(h,p,&c[p]);
    d->activate(h);
    double ph=0; c[2]=1.0f;   /* held bend = worst case */
    const int blocks = 48000/128*30;   /* 30 s of audio */
    struct timespec a,b;
    clock_gettime(CLOCK_MONOTONIC,&a);
    for(int k=0;k<blocks;k++){
        for(int i=0;i<128;i++){in[i]=(float)sin(ph); ph+=2*M_PI*110.0/48000.0;}
        d->run(h,128);
    }
    clock_gettime(CLOCK_MONOTONIC,&b);
    double el=(b.tv_sec-a.tv_sec)+(b.tv_nsec-a.tv_nsec)/1e9;
    printf("30 s d'audio traites en %.3f s -> %.2f%% d'un coeur (x86 de test)\n", el, el/30.0*100.0);
    d->cleanup(h); return 0;
}

/* Click detector: on a steady note with the bend held at the top, look
   for sudden sample to sample jumps in the output. A splice glitch shows
   up as a jump far larger than the natural slope of the waveform. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <lv2/core/lv2.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
extern const LV2_Descriptor* lv2_descriptor(uint32_t);
#ifndef NPORTS
#define NPORTS 21
#endif
int main(void){
    const double notes[5] = { 82.41, 110.0, 146.83, 220.0, 329.63 };
    const char* nm[5] = { "E2","A2","D3","A3","E4" };
    printf("  note   pics de craquement (sur 5 s de note tenue au sommet)\n");
    for (int k = 0; k < 5; ++k) {
        const LV2_Descriptor* d = lv2_descriptor(0);
        LV2_Handle h = d->instantiate(d, 48000, ".", NULL);
        float c[NPORTS]; memset(c, 0, sizeof c);
        float in[128], out[128];
        c[8]=50; c[9]=50; if (NPORTS>20){c[19]=50;c[20]=50;}
        d->connect_port(h,0,in); d->connect_port(h,1,out);
        for (int p=2;p<NPORTS;p++) d->connect_port(h,p,&c[p]);
        d->activate(h);
        double ph=0; const double f0=notes[k];
        for(int b=0;b<400;b++){for(int i=0;i<128;i++){in[i]=(float)sin(ph); ph+=2*M_PI*f0/48000.0;} d->run(h,128);}
        c[2]=1;
        for(int b=0;b<100;b++){for(int i=0;i<128;i++){in[i]=(float)sin(ph); ph+=2*M_PI*f0/48000.0;} d->run(h,128);}
        /* natural max slope of the shifted sine, for reference */
        const double nat = 2*M_PI*f0*2.0/48000.0;
        double worst=0; int count=0; float prev=0; int first=1;
        for(int b=0;b<1875;b++){
            for(int i=0;i<128;i++){in[i]=(float)sin(ph); ph+=2*M_PI*f0/48000.0;}
            d->run(h,128);
            for(int i=0;i<128;i++){
                if(!first){ double j=fabs(out[i]-prev)/nat; if(j>worst) worst=j; if(j>3.0) count++; }
                prev=out[i]; first=0;
            }
        }
        printf("  %-5s  saut max = %5.2f x la pente naturelle, %d sauts francs\n",
               nm[k], worst, count);
        d->cleanup(h);
    }
    return 0;
}

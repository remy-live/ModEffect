/* Hypothesis: the hardware dropped ONE release message, so the LOW port
   stays at 1 for ever. Does that reproduce "the low whammy stays stuck
   and the LED stays blue whatever I press"? */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <lv2/core/lv2.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
extern const LV2_Descriptor* lv2_descriptor(uint32_t);
static const LV2_Descriptor* d; static LV2_Handle h;
static float c[21], in[128], out[128]; static double ph = 0;
static void blocks(int n){ for(int b=0;b<n;b++){ for(int i=0;i<128;i++){in[i]=(float)sin(ph); ph+=2*M_PI*110.0/48000.0;} d->run(h,128);} }
static double diff(void){ double e=0; for(int i=0;i<128;i++){double v=out[i]-in[i]; e+=v*v;} return sqrt(e/128.0); }
int main(void){
    d = lv2_descriptor(0); h = d->instantiate(d,48000,".",NULL);
    memset(c,0,sizeof c); c[8]=300;c[9]=300;c[10]=300;
    d->connect_port(h,0,in); d->connect_port(h,1,out);
    for(int p=2;p<21;p++) d->connect_port(h,p,&c[p]);
    d->activate(h); blocks(400);
    printf("LOW appuye, puis son relachement est PERDU (port reste a 1)\n");
    c[3]=1; blocks(200);
    printf("  ecart a l'entree = %.4f (effet actif)\n", diff());
    printf("maintenant j'appuie et relache HIGH plusieurs fois:\n");
    for(int k=0;k<5;k++){
        c[2]=1; blocks(60);
        c[2]=0; blocks(400);   /* laisser la descente finir */
        printf("  essai %d: ecart=%.4f\n", k+1, diff());
    }
    printf("=> si l'ecart ne retombe jamais a 0, le symptome est reproduit\n");
    d->cleanup(h); return 0;
}

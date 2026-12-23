/* Une corde seule est un cas facile pour l'autocorrelation. Un accord,
   non : deux fondamentales concurrentes, pas de periode commune courte.
   Est-ce que la synchronisation tient encore ? */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <lv2/core/lv2.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
extern const LV2_Descriptor* lv2_descriptor(uint32_t);

static double ripple_of(const double* f, int nf, const char* name)
{
    const LV2_Descriptor* d = lv2_descriptor(0);
    LV2_Handle h = d->instantiate(d, 48000, ".", NULL);
    float c[23]; memset(c,0,sizeof c);
    float in[128], out[128];
    c[8]=1;c[9]=1;c[19]=1;c[20]=1;
    d->connect_port(h,0,in); d->connect_port(h,1,out);
    for(int p=2;p<23;p++) d->connect_port(h,p,&c[p]);
    d->activate(h);
    double ph[4]={0,0,0,0};
    for(int b=0;b<500;b++){
        for(int i=0;i<128;i++){
            double v=0; for(int k=0;k<nf;k++){ v+=sin(ph[k]); ph[k]+=2*M_PI*f[k]/48000.0; }
            in[i]=(float)(v/nf);
        }
        d->run(h,128);
    }
    c[2]=1;
    for(int b=0;b<200;b++){
        for(int i=0;i<128;i++){ double v=0; for(int k=0;k<nf;k++){v+=sin(ph[k]); ph[k]+=2*M_PI*f[k]/48000.0;} in[i]=(float)(v/nf);}
        d->run(h,128);
    }
    int W=(int)(8.0*48000.0/(f[0]*2.0)+0.5); if(W<128)W=128;
    double mn=1e9,mx=0,sum=0,acc=0; int cnt=0,accn=0;
    for(int b=0;b<750;b++){
        for(int i=0;i<128;i++){ double v=0; for(int k=0;k<nf;k++){v+=sin(ph[k]); ph[k]+=2*M_PI*f[k]/48000.0;} in[i]=(float)(v/nf);}
        d->run(h,128);
        for(int i=0;i<128;i++){
            acc+=(double)out[i]*out[i];
            if(++accn>=W){ double e=sqrt(acc/accn); if(e<mn)mn=e; if(e>mx)mx=e; sum+=e; cnt++; acc=0; accn=0; }
        }
    }
    double mean=sum/cnt, r = mean>1e-9?(mx-mn)/mean:0;
    printf("  %-22s tremblement %5.1f%%\n", name, r*100);
    d->cleanup(h);
    return r;
}

int main(void){
    double a[1]={110.0};
    double fifth[2]={110.0,164.81};
    double maj[3]={110.0,138.59,164.81};
    double open[4]={82.41,123.47,164.81,207.65};
    ripple_of(a,1,"corde seule (La)");
    ripple_of(fifth,2,"quinte (2 notes)");
    ripple_of(maj,3,"accord majeur (3)");
    ripple_of(open,4,"accord ouvert (4)");
    return 0;
}

/* Measures the amplitude warble of the shifted signal on a steady note:
   feed a sine, hold the bend at its top, then look at how much the RMS
   envelope wobbles. A free running granular shifter combs; a period
   synced one should not. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <lv2/core/lv2.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
extern const LV2_Descriptor* lv2_descriptor(uint32_t);

static void measure(double f0, int range2, int down, double* ripple, double* freq)
{
    const LV2_Descriptor* d = lv2_descriptor(0);
    LV2_Handle h = d->instantiate(d, 48000, ".", NULL);
    float c[21] = {0}; float in[128], out[128];
    c[8] = 1; c[9] = 1;              /* instant ramp */
    c[18] = range2 ? 1.0f : 0.0f;
    d->connect_port(h, 0, in); d->connect_port(h, 1, out);
    for (int p = 2; p < 21; ++p) d->connect_port(h, p, &c[p]);
    d->activate(h);

    double ph = 0;
    /* 1 s of clean signal first so the tracker locks */
    for (int b = 0; b < 375; ++b) {
        for (int i = 0; i < 128; ++i) { in[i] = (float)sin(ph); ph += 2*M_PI*f0/48000.0; }
        d->run(h, 128);
    }
    c[down ? 3 : 2] = 1.0f;
    for (int b = 0; b < 200; ++b) {
        for (int i = 0; i < 128; ++i) { in[i] = (float)sin(ph); ph += 2*M_PI*f0/48000.0; }
        d->run(h, 128);
    }
    /* Measure the ENVELOPE, over a window of 8 output periods. A shorter
       window than one output cycle just measures the carrier itself and
       reports huge fake ripple - which is what fooled the first run on
       the downward shift. */
    const double ratio = down ? 0.5 : (range2 ? 4.0 : 2.0);
    int W = (int)(8.0 * 48000.0 / (f0 * ratio) + 0.5);
    if (W < 128) W = 128;
    double mn = 1e9, mx = 0, sum = 0; int cnt = 0;
    long zc = 0, ns = 0; int prev = 0;
    double acc = 0; int accn = 0;
    for (int b = 0; b < 750; ++b) {
        for (int i = 0; i < 128; ++i) { in[i] = (float)sin(ph); ph += 2*M_PI*f0/48000.0; }
        d->run(h, 128);
        for (int i = 0; i < 128; ++i) {
            acc += (double)out[i]*out[i];
            if (++accn >= W) {
                double e = sqrt(acc/accn);
                if (e < mn) mn = e; if (e > mx) mx = e;
                sum += e; cnt++;
                acc = 0; accn = 0;
            }
            int s = out[i] > 0.0f; if (s && !prev) zc++; prev = s; ns++;
        }
    }
    const double mean = sum/cnt;
    *ripple = mean > 1e-9 ? (mx - mn)/mean : 0.0;
    *freq = (double)zc * 48000.0 / (double)ns;
    d->cleanup(h);
}

int main(void)
{
    const double notes[5] = { 82.41, 110.0, 146.83, 220.0, 329.63 };
    const char* nm[5] = { "E2", "A2", "D3", "A3", "E4" };
    double worst = 0;
    printf("  note   up1      up2      down1\n");
    for (int i = 0; i < 5; ++i) {
        double r1, f1, r2, f2, r3, f3;
        measure(notes[i], 0, 0, &r1, &f1);
        measure(notes[i], 1, 0, &r2, &f2);
        measure(notes[i], 0, 1, &r3, &f3);
        printf("  %-5s  %5.1f%%   %5.1f%%   %5.1f%%   (%.0f/%.0f/%.0f Hz, attendu %.0f/%.0f/%.0f)\n",
               nm[i], r1*100, r2*100, r3*100, f1, f2, f3,
               notes[i]*2, notes[i]*4, notes[i]/2);
        if (r1 > worst) worst = r1;
        if (r2 > worst) worst = r2;
        if (r3 > worst) worst = r3;
    }
    printf("  tremblement max: %.1f%%\n", worst*100);
    return 0;
}

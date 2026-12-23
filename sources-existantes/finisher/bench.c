#define _GNU_SOURCE
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <lv2/core/lv2.h>
#include "control-input-port-change-request.h"
#include <lv2/urid/urid.h>
#include <lv2/state/state.h>
#include <lv2/worker/worker.h>
#include <lv2/atom/atom.h>
#include "mod-hmi.h"
#include <stdlib.h>
#include <unistd.h>

extern const LV2_Descriptor *lv2_descriptor(uint32_t);
#define NP 47
#define LAT 64
#define FS 48000.0
#define BLK 256
static float ports[NP];
static float inb[BLK], outb[BLK], inb2[BLK], outb2[BLK];
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } else { printf("ok   " __VA_ARGS__); printf("\n"); } } while (0)

static int kx_calls = 0, kx_refuse = 0;
static LV2_ControlInputPort_Change_Status req(void *h, uint32_t i, float v)
{ (void)h; kx_calls++; if (kx_refuse) return LV2_CONTROL_INPUT_PORT_CHANGE_ERR_UNKNOWN; ports[i] = v; return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS; }

/* --- urid / state / worker minimalistes pour le banc --- */
static const char *uris[64]; static int n_uris = 0;
static LV2_URID map_uri(LV2_URID_Map_Handle h, const char *u) { (void)h; for (int i = 0; i < n_uris; i++) if (!strcmp(uris[i], u)) return i + 1; uris[n_uris] = u; return ++n_uris; }
static LV2_URID_Map urid_map = { NULL, map_uri };
static unsigned char st_blob[8192]; static size_t st_size; static uint32_t st_key, st_type;
static LV2_State_Status st_store(LV2_State_Handle h, uint32_t key, const void *v, size_t sz, uint32_t type, uint32_t flags)
{ (void)h; (void)flags; if (sz > sizeof st_blob) return LV2_STATE_ERR_UNKNOWN; memcpy(st_blob, v, sz); st_size = sz; st_key = key; st_type = type; return LV2_STATE_SUCCESS; }
static const void *st_retrieve(LV2_State_Handle h, uint32_t key, size_t *sz, uint32_t *type, uint32_t *flags)
{ (void)h; if (key != st_key) return NULL; *sz = st_size; *type = st_type; *flags = 0; return st_blob; }
static const LV2_Descriptor *g_d; static LV2_Handle g_h; static int work_calls = 0;
static LV2_Worker_Status sched_work(LV2_Worker_Schedule_Handle h, uint32_t sz, const void *data)
{ (void)h; work_calls++; const LV2_Worker_Interface *w = g_d->extension_data(LV2_WORKER__interface); return w->work(g_h, NULL, NULL, sz, data); }
static LV2_Worker_Schedule sched = { NULL, sched_work };
static LV2_Feature f_map = { LV2_URID__map, &urid_map }, f_sched = { LV2_WORKER__schedule, &sched };
/* HMI simulé : compte les envois, garde le dernier texte */
static int n_led = 0, n_value = 0, n_popup = 0, last_led = -1; static char last_value[16], last_title[16], last_body[32];
static int n_screen = 0; static void *a_nav, *a_adj; static char nav_lab[16], nav_val[16], nav_uni[16], adj_lab[16], adj_val[16], adj_uni[16]; static float adj_ind = -1, nav_ind = -1;
static void rec(void *a, int kind, const char *txt, float f) { n_screen++;
  char *dst = NULL; if (a == a_nav) dst = kind == 0 ? nav_lab : kind == 1 ? nav_val : kind == 2 ? nav_uni : NULL; else if (a == a_adj) dst = kind == 0 ? adj_lab : kind == 1 ? adj_val : kind == 2 ? adj_uni : NULL;
  if (dst && txt) strncpy(dst, txt, 15); if (kind == 3) { if (a == a_nav) nav_ind = f; else if (a == a_adj) adj_ind = f; } }
static void h_led_blink(void *h, void *a, MOD_HMI_LED_Colour c, int on, int off) { (void)h;(void)a;(void)on;(void)off; n_led++; last_led = c; }
static void h_led_bright(void *h, void *a, MOD_HMI_LED_Colour c, int br) { (void)h;(void)a;(void)br; n_led++; last_led = c; }
static void h_label(void *h, void *a, const char *l) { (void)h; rec(a, 0, l, 0); }
static void h_value(void *h, void *a, const char *v) { (void)h; if (a == a_nav || a == a_adj) { rec(a, 1, v, 0); return; } n_value++; strncpy(last_value, v, 15); }
static void h_unit(void *h, void *a, const char *u) { (void)h; rec(a, 2, u, 0); }
static void h_ind(void *h, void *a, float p) { (void)h; rec(a, 3, NULL, p); }
static void h_popup(void *h, void *a, MOD_HMI_Popup_Style st, const char *t, const char *m) { (void)h;(void)a;(void)st; n_popup++; strncpy(last_title, t, 15); strncpy(last_body, m, 31); }
static MOD_HMI_WidgetControl hmi = { NULL, MOD_HMI_WIDGETCONTROL_SIZE_POPUP_MESSAGE, h_led_blink, h_led_bright, h_label, h_value, h_unit, h_ind, h_popup };
static LV2_Feature f_hmi = { MOD_HMI__WidgetControl, &hmi };

static LV2_Handle make(const LV2_Descriptor *d, int with_kx)
{
    static LV2_ControlInputPort_Change_Request k = { NULL, req };
    static LV2_Feature f = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &k };
    const LV2_Feature *fl[] = { &f, NULL };
    const LV2_Feature *none[] = { NULL };
    const LV2_Feature *full[] = { &f, &f_map, &f_sched, &f_hmi, NULL };
    LV2_Handle h = d->instantiate(d, FS, with_kx == 2 ? "/tmp/finisher-bench-bundle/" : ".", with_kx == 2 ? full : (with_kx ? fl : none));
    if (with_kx == 2) { g_d = d; g_h = h; }
    for (int i = 2; i < NP; i++) if (i != 26 && i != 27) d->connect_port(h, i, &ports[i]);
    d->connect_port(h, 0, inb); d->connect_port(h, 1, outb);
    d->connect_port(h, 26, inb2); d->connect_port(h, 27, outb2);
    d->activate(h);
    return h;
}
static void defaults(void) { memset(ports, 0, sizeof ports); ports[5]=50; ports[6]=50; ports[7]=50; ports[8]=40; ports[13]=30; ports[14]=-90; ports[15]=900; ports[16]=0; ports[17]=110; ports[18]=0; ports[19]=0; ports[20]=0; ports[21]=-0.5f; ports[23]=1; ports[24]=0; ports[28]=1;
  ports[29]=0;ports[30]=0;ports[31]=0;ports[32]=50;ports[33]=50;ports[34]=50;ports[35]=40;ports[36]=30;ports[37]=900;ports[38]=0;ports[39]=110;ports[40]=0;ports[41]=0;ports[42]=0;ports[43]=-60;ports[44]=-0.5f; ports[45]=0.5f; ports[46]=0.5f; memset(inb2,0,sizeof inb2); }

/* amplitude de sortie en dB relative pour une sinus à f, après stabilisation */
static double gain_db(const LV2_Descriptor *d, LV2_Handle h, double f, double amp)
{
    double ph = 0, peak = 0; int blocks = 200;
    for (int b = 0; b < blocks; b++) {
        for (int i = 0; i < BLK; i++) { inb[i] = (float)(amp * sin(ph)); ph += 2*M_PI*f/FS; }
        d->run(h, BLK);
        if (b > blocks - 40) for (int i = 0; i < BLK; i++) if (fabs(outb[i]) > peak) peak = fabs(outb[i]);
    }
    return 20*log10(peak/amp);
}

int main(void)
{
    const LV2_Descriptor *d = lv2_descriptor(0);
    LV2_Handle h;

    /* 1. plat : magic 0 → EQ seule, tout à 0 → transparent (hors coupe-bas) */
    defaults(); ports[5] = 0; ports[8] = 20; h = make(d, 0);
    double g = gain_db(d, h, 1000, 0.1);
    CHECK(fabs(g) < 0.05, "plat : %.3f dB a 1 kHz", g);
    g = gain_db(d, h, 20, 0.1);
    CHECK(g < -2.5 && g > -3.5, "coupe-bas 20 Hz : %.2f dB a 20 Hz", g);

    /* 2. bandes */
    ports[2] = 6; d->run(h, BLK); g = gain_db(d, h, 60, 0.1);
    CHECK(g > 4.5 && g < 6.5, "bass +6 : %.2f dB a 60 Hz", g);
    g = gain_db(d, h, 4000, 0.1); CHECK(fabs(g) < 0.3, "bass +6 n'atteint pas 4 kHz : %.2f dB", g);
    ports[2] = 0; ports[3] = -6; g = gain_db(d, h, 900, 0.1);
    CHECK(g > -6.5 && g < -5.5, "mid -6 : %.2f dB a 900 Hz", g);
    ports[3] = 0; ports[4] = 6; g = gain_db(d, h, 11000, 0.1);
    CHECK(g > 4.5 && g < 6.5, "treble +6 : %.2f dB a 11 kHz", g);
    g = gain_db(d, h, 200, 0.1); CHECK(fabs(g) < 0.3, "treble +6 n'atteint pas 200 Hz : %.2f dB", g);
    ports[4] = 0;

    /* 3. compresseur : fort et faible signaux se rapprochent */
    ports[5] = 100; ports[6] = 100; ports[7] = 0;
    gain_db(d, h, 1000, 0.05); gain_db(d, h, 1000, 0.05);   /* le seuil se cale sur un jeu doux */
    { /* ATTAQUE : saut de 0.05 a 0.4, la premiere crete (< 3 ms) doit passer entiere */
      double ph = 0, pk1 = 0, pk20 = 0; int b2;
      for (b2 = 0; b2 < 2; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = (float)(0.4*sin(ph)); ph += 2*M_PI*1000/FS; } d->run(h, BLK);
        for (int i = LAT; i < 144 + LAT && b2 == 0; i++) if (fabs(outb[i]) > pk1) pk1 = fabs(outb[i]); }
      double ga = 20*log10(pk1/0.4);
      CHECK(ga > -1.0, "attaque : premiere crete a %+.2f dB (intacte)", ga);
      for (; b2 < 60; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = (float)(0.4*sin(ph)); ph += 2*M_PI*1000/FS; } d->run(h, BLK);
        if (b2 > 40) for (int i = 0; i < BLK; i++) if (fabs(outb[i]) > pk20) pk20 = fabs(outb[i]); }
      double gs = 20*log10(pk20/0.4);
      CHECK(gs < ga - 1.0 && gs > -6.5, "tenue : apres 250 ms le niveau est ramene doucement (%+.2f dB)", gs); }

    /* 4. exciteur ajoute du haut */
    ports[6] = 0; ports[7] = 100; d->run(h, BLK);
    { /* bright cree une 3e harmonique sur un 4 kHz (Goertzel a 12 kHz), absente a bright 0 */
      double h3[2]; float brv[2] = { 100, 0 };
      for (int v = 0; v < 2; v++) { ports[7] = brv[v]; d->run(h, BLK);
        double ph = 0; for (int b2 = 0; b2 < 60; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.3f*(float)sin(ph); ph += 2*M_PI*4000/FS; } d->run(h, BLK); }
        int N = 4800; float buf[4800]; int k = 0;
        while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.3f*(float)sin(ph); ph += 2*M_PI*4000/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
        double s1=0,c1=0,s3=0,c3=0; for (int i = 0; i < N; i++) { s1 += buf[i]*sin(2*M_PI*4000*i/FS); c1 += buf[i]*cos(2*M_PI*4000*i/FS); s3 += buf[i]*sin(2*M_PI*12000*i/FS); c3 += buf[i]*cos(2*M_PI*12000*i/FS); }
        h3[v] = 20*log10(sqrt(s3*s3+c3*c3)/sqrt(s1*s1+c1*c1)); }
      CHECK(h3[0] > -35 && h3[0] < -10, "bright 100 : 3e harmonique a %.1f dB", h3[0]);
      CHECK(h3[1] < h3[0] - 20, "bright 0 : 3e harmonique a %.1f dB", h3[1]);
      ports[7] = 100; }
    g = gain_db(d, h, 200, 0.2); CHECK(fabs(g) < 0.3, "bright ne touche pas 200 Hz : %.2f dB", g);

    /* 5. plafond doux */
    ports[7] = 0; ports[9] = 12; g = gain_db(d, h, 1000, 0.9);
    double pk = 0.9 * pow(10, g/20); CHECK(pk < 1.0, "plafond : crete %.3f < 1", pk);
    ports[9] = 0;

    /* 6. bypass */
    ports[10] = 1; for (int i = 0; i < BLK; i++) inb[i] = (float)i; d->run(h, BLK);
    for (int i = 0; i < BLK; i++) inb[i] = (float)(BLK + i); d->run(h, BLK);
    { int ok = 1; for (int i = 0; i < BLK; i++) if (outb[i] != (float)(BLK + i - LAT)) ok = 0;
      CHECK(ok, "bypass bit a bit, retarde de %d echantillons", LAT); }
    CHECK(ports[22] == (float)LAT, "latence declaree : %.0f", ports[22]);
    ports[10] = 0;
    d->cleanup(h);

    /* 7. préréglages via kx */
    defaults(); h = make(d, 1);
    d->run(h, BLK); ports[11] = 1; d->run(h, BLK);
    CHECK(kx_calls == 16, "preset GUIT AC : %d demandes kx", kx_calls);
    CHECK(ports[2] == 1.5f && ports[3] == -2.0f && ports[8] == 60.f, "ports ecrits : bass %.1f mid %.1f lowcut %.0f", ports[2], ports[3], ports[8]);
    { double before = gain_db(d, h, 60, 0.1);
      ports[2] = 5; d->run(h, BLK);               /* l'utilisateur retouche aussitot apres le preset */
      g = gain_db(d, h, 60, 0.1); CHECK(g > before + 2.5, "retouche adoptee sans delai : %.2f -> %.2f dB a 60 Hz", before, g); }
    /* host qui refuse : le son change quand même */
    kx_refuse = 1; ports[11] = 5; d->run(h, BLK);
    g = gain_db(d, h, 11000, 0.1); CHECK(g > 2.5, "preset AIR refuse par le host mais audible : %.2f dB a 11 kHz", g);
    d->cleanup(h);

    /* 7b. souffle : bruit blanc a -70 dB avec BRIGHT/WARMTH a fond, sans gate : pas amplifie */
    { defaults(); ports[5]=100; ports[6]=0; ports[7]=100; ports[13]=100; ports[14]=-90; ports[8]=20; h = make(d, 0);
      double ei = 0, eo = 0; srand(3);
      for (int b2 = 0; b2 < 300; b2++) { for (int i = 0; i < BLK; i++) inb[i] = 3.16e-4f * (2.f*rand()/RAND_MAX - 1.f); d->run(h, BLK);
        if (b2 > 100) for (int i = 0; i < BLK; i++) { ei += inb[i]*inb[i]; eo += outb[i]*outb[i]; } }
      double dn = 10*log10(eo/ei); CHECK(dn < 1.0, "souffle : bruit de fond %+.2f dB (bright+warmth 100)", dn);
      /* gate a -60 : le meme bruit tombe d'au moins 15 dB */
      ports[14] = -60; d->run(h, BLK); ei = eo = 0;
      for (int b2 = 0; b2 < 300; b2++) { for (int i = 0; i < BLK; i++) inb[i] = 3.16e-4f * (2.f*rand()/RAND_MAX - 1.f); d->run(h, BLK);
        if (b2 > 100) for (int i = 0; i < BLK; i++) { ei += inb[i]*inb[i]; eo += outb[i]*outb[i]; } }
      dn = 10*log10(eo/ei); CHECK(dn < -15.0, "gate -60 : bruit a %+.2f dB", dn);
      /* et un signal a -20 dB passe intact, y compris sa PREMIERE demi-periode gate ferme */
      { for (int i = 0; i < BLK; i++) inb[i] = 0; for (int b2 = 0; b2 < 100; b2++) d->run(h, BLK);   /* silence : gate ferme */
        double ph = 0, pk = 0; for (int i = 0; i < BLK; i++) { inb[i] = 0.1f*(float)sin(ph); ph += 2*M_PI*1000/FS; } d->run(h, BLK);
        for (int i = LAT; i < 48 + LAT; i++) if (fabs(outb[i]) > pk) pk = fabs(outb[i]);
        double ga = 20*log10(pk/0.1); CHECK(ga > -1.0, "gate ferme : la premiere crete passe (%+.2f dB)", ga); }
      g = gain_db(d, h, 1000, 0.1); CHECK(fabs(g) < 1.5, "gate -60 : signal a -20 dB passe (%+.2f dB)", g);
      /* warmth : un 100 Hz a 0.3 produit du 200 Hz (Goertzel) */
      ports[14] = -90; ports[7] = 0; ports[13] = 100; ports[2]=0; double ph = 0;
      for (int b2 = 0; b2 < 100; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.3f*(float)sin(ph); ph += 2*M_PI*100/FS; } d->run(h, BLK); }
      double s1=0,c1=0,s2=0,c2=0; int N = 4800; float buf[4800]; int k=0;
      while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.3f*(float)sin(ph); ph += 2*M_PI*100/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
      for (int i = 0; i < N; i++) { s1 += buf[i]*sin(2*M_PI*100*i/FS); c1 += buf[i]*cos(2*M_PI*100*i/FS); s2 += buf[i]*sin(2*M_PI*200*i/FS); c2 += buf[i]*cos(2*M_PI*200*i/FS); }
      double h2 = 20*log10(sqrt(s2*s2+c2*c2)/sqrt(s1*s1+c1*c1));
      CHECK(h2 > -30 && h2 < -8, "warmth 100 : 2e harmonique a %.1f dB sous la fondamentale", h2);
      ports[13] = 0; d->run(h, BLK); k = 0; s1=c1=s2=c2=0;
      while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.3f*(float)sin(ph); ph += 2*M_PI*100/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
      for (int i = 0; i < N; i++) { s1 += buf[i]*sin(2*M_PI*100*i/FS); c1 += buf[i]*cos(2*M_PI*100*i/FS); s2 += buf[i]*sin(2*M_PI*200*i/FS); c2 += buf[i]*cos(2*M_PI*200*i/FS); }
      double h0 = 20*log10(sqrt(s2*s2+c2*c2)/sqrt(s1*s1+c1*c1));
      CHECK(h0 < h2 - 20, "warmth 0 : 2e harmonique a %.1f dB", h0);
      /* mid freq deplace la cloche */
      ports[3] = -6; ports[15] = 400; d->run(h, BLK); g = gain_db(d, h, 400, 0.1); CHECK(g < -4.5, "mid -6 a 400 Hz : %.2f dB", g);
      g = gain_db(d, h, 2000, 0.1); CHECK(g > -2.0, "mid -6 @400 laisse 2 kHz : %.2f dB", g);
      d->cleanup(h); }

    /* 7c. BUILD4 : repliement, attack, body, anti-clic, sidechain */
    { /* repliement : 10 kHz dans l'exciteur a fond ; les harmoniques 30/40 kHz replient a 18/8 kHz */
      defaults(); ports[5]=100; ports[6]=0; ports[7]=100; ports[13]=0; ports[8]=20; h = make(d, 0);
      double ph = 0; for (int b2 = 0; b2 < 60; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.5f*(float)sin(ph); ph += 2*M_PI*10000/FS; } d->run(h, BLK); }
      int N = 4800; float buf[4800]; int k = 0;
      while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.5f*(float)sin(ph); ph += 2*M_PI*10000/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
      double s1=0,c1=0,s8=0,c8=0; for (int i = 0; i < N; i++) { s1 += buf[i]*sin(2*M_PI*10000*i/FS); c1 += buf[i]*cos(2*M_PI*10000*i/FS); s8 += buf[i]*sin(2*M_PI*8000*i/FS); c8 += buf[i]*cos(2*M_PI*8000*i/FS); }
      double al = 20*log10(sqrt(s8*s8+c8*c8)/sqrt(s1*s1+c1*c1));
      CHECK(al < -45, "repliement : composante a 8 kHz a %.1f dB sous les 10 kHz", al);
      d->cleanup(h); }
    { /* attack : burst 0.05 -> 0.5 ; +100 grossit la premiere crete, -100 la rabote, par rapport a 0 */
      double pk[3]; float amt[3] = { 0, 100, -100 };
      for (int v = 0; v < 3; v++) { defaults(); ports[5]=0; ports[8]=20; ports[16]=amt[v]; h = make(d, 0);
        double ph = 0; for (int b2 = 0; b2 < 40; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.05f*(float)sin(ph); ph += 2*M_PI*1000/FS; } d->run(h, BLK); }
        for (int i = 0; i < BLK; i++) { inb[i] = 0.5f*(float)sin(ph); ph += 2*M_PI*1000/FS; } d->run(h, BLK);
        pk[v] = 0; for (int i = LAT; i < 96 + LAT; i++) if (fabs(outb[i]) > pk[v]) pk[v] = fabs(outb[i]);
        d->cleanup(h); }
      CHECK(20*log10(pk[1]/pk[0]) > 2.5, "attack +100 : premiere crete %+.2f dB", 20*log10(pk[1]/pk[0]));
      CHECK(20*log10(pk[2]/pk[0]) < -2.0, "attack -100 : premiere crete %+.2f dB", 20*log10(pk[2]/pk[0]));
      /* et en regime etabli, attack ne change rien */
      defaults(); ports[5]=0; ports[8]=20; ports[16]=100; h = make(d, 0); g = gain_db(d, h, 1000, 0.1); CHECK(fabs(g) < 0.5, "attack +100 : regime etabli %+.2f dB", g); d->cleanup(h); }
    { defaults(); ports[5]=0; ports[8]=20; ports[17]=110; ports[18]=12; h = make(d, 0);
      g = gain_db(d, h, 110, 0.1); CHECK(g < -10, "body cut 12 @110 : %.2f dB a 110 Hz", g);
      g = gain_db(d, h, 220, 0.1); CHECK(g > -1.5, "body cut 12 @110 : %.2f dB a 220 Hz", g);
      d->cleanup(h); }
    { /* anti-clic : saut OUTPUT -12 -> +12 sur un 100 Hz : pas de marche entre deux echantillons */
      defaults(); ports[5]=0; ports[8]=20; ports[9]=-12; h = make(d, 0);
      double ph = 0; for (int b2 = 0; b2 < 20; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.05f*(float)sin(ph); ph += 2*M_PI*100/FS; } d->run(h, BLK); }
      ports[9] = 12; float prev = outb[BLK-1]; double mx = 0;
      for (int i = 0; i < BLK; i++) { inb[i] = 0.05f*(float)sin(ph); ph += 2*M_PI*100/FS; } d->run(h, BLK);
      for (int i = 0; i < BLK; i++) { if (fabs(outb[i]-prev) > mx) mx = fabs(outb[i]-prev); prev = outb[i]; }
      CHECK(mx < 0.004, "anti-clic : plus grande marche %.5f (sinus 100 Hz lui-meme : 0.0007)", mx);
      /* idem sur BASS +12 -> -12 (coefficients de biquad) */
      ports[9] = 0; ports[2] = 12; for (int b2 = 0; b2 < 40; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.05f*(float)sin(ph); ph += 2*M_PI*100/FS; } d->run(h, BLK); }
      ports[2] = -12; prev = outb[BLK-1]; mx = 0;
      for (int i = 0; i < BLK; i++) { inb[i] = 0.05f*(float)sin(ph); ph += 2*M_PI*100/FS; } d->run(h, BLK);
      for (int i = 0; i < BLK; i++) { if (fabs(outb[i]-prev) > mx) mx = fabs(outb[i]-prev); prev = outb[i]; }
      CHECK(mx < 0.004, "anti-clic biquad : plus grande marche %.5f", mx);
      d->cleanup(h); }
    { /* multibande : un 60 Hz fort compresse SA bande, le 1 kHz faible ne bouge pas */
      defaults(); ports[5]=100; ports[6]=100; ports[7]=0; ports[13]=0; ports[8]=20; h = make(d, 0);
      double ph1 = 0, ph2 = 0, lv[2]; int N = 4800; float buf[4800];
      for (int phase = 0; phase < 2; phase++) {
        for (int b2 = 0; b2 < 150; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.02f*(float)sin(ph1) + (phase ? 0.6f*(float)sin(ph2) : 0.f); ph1 += 2*M_PI*1000/FS; ph2 += 2*M_PI*60/FS; } d->run(h, BLK); }
        int k = 0; while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.02f*(float)sin(ph1) + (phase ? 0.6f*(float)sin(ph2) : 0.f); ph1 += 2*M_PI*1000/FS; ph2 += 2*M_PI*60/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
        double s1=0,c1=0; for (int i = 0; i < N; i++) { s1 += buf[i]*sin(2*M_PI*1000*i/FS); c1 += buf[i]*cos(2*M_PI*1000*i/FS); }
        lv[phase] = 20*log10(sqrt(s1*s1+c1*c1)); }
      CHECK(fabs(lv[1]-lv[0]) < 0.5, "multibande : le 1 kHz bouge de %+.2f dB quand le 60 Hz arrive", lv[1]-lv[0]);
      /* niveleur : la reduction est forte a l'arrivee du 60 Hz puis le seuil s'adapte (2 s) */
      { ports[14]=-90; d->activate(h); double grmin = 0; ph1 = ph2 = 0;
        for (int b2 = 0; b2 < 150; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.02f*(float)sin(ph1); ph1 += 2*M_PI*1000/FS; } d->run(h, BLK); }
        for (int b2 = 0; b2 < 60; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.02f*(float)sin(ph1) + 0.6f*(float)sin(ph2); ph1 += 2*M_PI*1000/FS; ph2 += 2*M_PI*60/FS; } d->run(h, BLK); if (ports[12] < grmin) grmin = ports[12]; }
        CHECK(grmin < -2.0, "multibande : la bande grave est bien compressee a l'arrivee (GR %.2f dB)", grmin); }
      d->cleanup(h); }
    { /* somme des bandes plate : comp actif mais ratio ~1 (magic 1 %) → passage transparent a 100 Hz, 1 kHz, 10 kHz */
      defaults(); ports[5]=1; ports[6]=100; ports[7]=0; ports[13]=0; ports[8]=20; h = make(d, 0);
      double g1 = gain_db(d, h, 100, 0.1), g2 = gain_db(d, h, 1000, 0.1), g3 = gain_db(d, h, 10000, 0.1);
      CHECK(fabs(g1) < 0.3 && fabs(g2) < 0.3 && fabs(g3) < 0.3, "crossover plat : %+.2f / %+.2f / %+.2f dB", g1, g2, g3);
      d->cleanup(h); }
    { /* limiteur : 1 kHz a 1.5 → crete <= plafond -0.5 dB ; a 0.5 → transparent et retarde de LAT */
      defaults(); ports[5]=0; ports[8]=20; h = make(d, 0);
      double ph = 0, pk = 0; for (int b2 = 0; b2 < 100; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 1.5f*(float)sin(ph); ph += 2*M_PI*1000/FS; } d->run(h, BLK); if (b2 > 20) for (int i = 0; i < BLK; i++) if (fabs(outb[i]) > pk) pk = fabs(outb[i]); }
      double ceil = pow(10, -0.5/20);
      CHECK(pk <= ceil + 1e-4 && pk > ceil - 0.05, "limiteur : crete %.4f pour plafond %.4f", pk, ceil);
      /* transparence : fondamentale a 0.5 exactement, residu (tout sauf la fondamentale) < -80 dB */
      for (int pass = 0; pass < 2; pass++) {
        d->cleanup(h); h = make(d, 0); ph = 0;
        if (pass) { for (int b2 = 0; b2 < 40; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 1.5f*(float)sin(ph); ph += 2*M_PI*1000/FS; } d->run(h, BLK); } }
        int warm = pass ? 190 : 20;
        for (int b2 = 0; b2 < warm; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.5f*(float)sin(ph); ph += 2*M_PI*1000/FS; } d->run(h, BLK); }
        int N = 4800; float buf[4800]; int k = 0;
        while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.5f*(float)sin(ph); ph += 2*M_PI*1000/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
        double s1=0,c1=0,et=0; for (int i = 0; i < N; i++) { s1 += buf[i]*sin(2*M_PI*1000*i/FS); c1 += buf[i]*cos(2*M_PI*1000*i/FS); et += buf[i]*buf[i]; }
        double amp = 2*sqrt(s1*s1+c1*c1)/N, ef = amp*amp/2*N, res = 10*log10((et-ef > 0 ? et-ef : 1e-30)/ef);
        CHECK(fabs(amp-0.5) < 1e-4 && res < -80, "limiteur %s : fondamentale %.5f, residu %.1f dB", pass ? "revenu a 1 apres limitation" : "transparent sous le plafond", amp, res); }
      /* pic isole de 3.0 dans le silence : l'anticipation l'attrape */
      for (int i = 0; i < BLK; i++) inb[i] = 0; for (int b2 = 0; b2 < 30; b2++) d->run(h, BLK);
      inb[100] = 3.0f; d->run(h, BLK); pk = 0; for (int i = 0; i < BLK; i++) if (fabs(outb[i]) > pk) pk = fabs(outb[i]);
      inb[100] = 0; d->run(h, BLK); for (int i = 0; i < BLK; i++) if (fabs(outb[i]) > pk) pk = fabs(outb[i]);
      CHECK(pk <= ceil + 1e-4 && pk > 0.5, "limiteur : pic isole de 3.0 sort a %.4f", pk);
      d->cleanup(h); }
    { /* de-esseur : 1 kHz + 6.5 kHz a egalite ; DEESS 100 baisse le 6.5 k, pas le 1 k */
      double l1[2], l6[2]; float amt[2] = { 0, 100 };
      for (int v = 0; v < 2; v++) { defaults(); ports[5]=100; ports[6]=0; ports[7]=0; ports[13]=0; ports[8]=20; ports[19]=amt[v]; h = make(d, 0);
        double pa = 0, pb = 0; int N = 4800; float buf[4800];
        for (int b2 = 0; b2 < 150; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.2f*(float)sin(pa) + 0.2f*(float)sin(pb); pa += 2*M_PI*1000/FS; pb += 2*M_PI*6500/FS; } d->run(h, BLK); }
        int k = 0; while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.2f*(float)sin(pa) + 0.2f*(float)sin(pb); pa += 2*M_PI*1000/FS; pb += 2*M_PI*6500/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
        double s1=0,c1=0,s6=0,c6=0; for (int i = 0; i < N; i++) { s1 += buf[i]*sin(2*M_PI*1000*i/FS); c1 += buf[i]*cos(2*M_PI*1000*i/FS); s6 += buf[i]*sin(2*M_PI*6500*i/FS); c6 += buf[i]*cos(2*M_PI*6500*i/FS); }
        l1[v] = 20*log10(sqrt(s1*s1+c1*c1)); l6[v] = 20*log10(sqrt(s6*s6+c6*c6)); d->cleanup(h); }
      CHECK(l6[1] - l6[0] < -4.0, "de-ess 100 : 6.5 kHz a %+.2f dB", l6[1]-l6[0]);
      CHECK(fabs(l1[1] - l1[0]) < 0.3, "de-ess 100 : 1 kHz a %+.2f dB", l1[1]-l1[0]);
      /* une guitare brillante sans sifflante : 1 kHz a 0.2 + 6.5 kHz a 0.03 (-16 dB) → rien */
      { defaults(); ports[5]=100; ports[6]=0; ports[7]=0; ports[13]=0; ports[8]=20; ports[19]=100; h = make(d, 0);
        double pa = 0, pb = 0; int N = 4800; float buf[4800];
        for (int b2 = 0; b2 < 150; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.2f*(float)sin(pa) + 0.03f*(float)sin(pb); pa += 2*M_PI*1000/FS; pb += 2*M_PI*6500/FS; } d->run(h, BLK); }
        int k = 0; while (k < N) { for (int i = 0; i < BLK; i++) { inb[i] = 0.2f*(float)sin(pa) + 0.03f*(float)sin(pb); pa += 2*M_PI*1000/FS; pb += 2*M_PI*6500/FS; } d->run(h, BLK); for (int i = 0; i < BLK && k < N; i++) buf[k++] = outb[i]; }
        double s6=0,c6=0; for (int i = 0; i < N; i++) { s6 += buf[i]*sin(2*M_PI*6500*i/FS); c6 += buf[i]*cos(2*M_PI*6500*i/FS); }
        double l = 20*log10(sqrt(s6*s6+c6*c6)/ (0.03*N/2));
        CHECK(fabs(l) < 0.5, "de-ess 100 : aigu discret (-16 dB) laisse a %+.2f dB", l); d->cleanup(h); } }
    { /* match : OUTPUT +6 dB en service, puis bypass → meme volume avec MATCH, pas sans */
      defaults(); ports[5]=0; ports[8]=20; ports[9]=6; h = make(d, 0);
      gain_db(d, h, 1000, 0.1); gain_db(d, h, 1000, 0.1); gain_db(d, h, 1000, 0.1);   /* ~3 s de mesure */
      double ge = gain_db(d, h, 1000, 0.1);
      ports[10] = 1; ports[20] = 0; double gb = gain_db(d, h, 1000, 0.1);
      ports[20] = 1; gain_db(d, h, 1000, 0.1); double gm = gain_db(d, h, 1000, 0.1);
      CHECK(fabs(gb) < 0.1, "bypass sans match : %+.2f dB", gb);
      CHECK(fabs(gm - ge) < 0.5, "bypass avec match : %+.2f dB (effet %+.2f dB)", gm, ge);
      d->cleanup(h); }

    { /* les trois nouveaux presets chargent et ecrivent 13 ports chacun */
      defaults(); h = make(d, 1); d->run(h, BLK); kx_refuse = 0;
      for (int pr = 7; pr <= 9; pr++) { kx_calls = 0; ports[11] = (float)pr; d->run(h, BLK);
        CHECK(kx_calls == 16, "preset %d : %d demandes kx", pr, kx_calls); }
      CHECK(ports[19] == 50.f && ports[16] == -30.f && ports[8] == 100.f, "CHOEURS : deess %.0f attack %.0f lowcut %.0f", ports[19], ports[16], ports[8]);
      d->cleanup(h); }

    /* 7d. FAVORIS : rangement, rappel, etat, fichier, pedalboard */
    { if (system("rm -rf /tmp/finisher-bench-bundle && mkdir -p /tmp/finisher-bench-bundle")) {}
      defaults(); h = make(d, 2); kx_refuse = 0;
      for (int b2 = 0; b2 < 500; b2++) d->run(h, BLK);               /* > 2 s : STORE armé */
      ports[2] = 5; ports[14] = -50; d->run(h, BLK);
      CHECK(ports[25] == 0, "FAV 1 vide : etat %.0f", ports[25]);
      work_calls = 0; ports[24] = 1; d->run(h, BLK); ports[24] = 0; d->run(h, BLK);
      CHECK(ports[25] == 1 && work_calls == 1, "STORE : etat %.0f, fichier ecrit %d fois", ports[25], work_calls);
      CHECK(access("/tmp/finisher-bench-bundle/finisher-favs.bin", R_OK) == 0, "fichier finisher-favs.bin present");
      ports[2] = 0; d->run(h, BLK); CHECK(ports[25] == 2, "retouche : etat %.0f (modifie)", ports[25]);
      ports[23] = 2; d->run(h, BLK); CHECK(ports[2] == 0.f, "FAV 2 vide : rien ne bouge (bass %.1f)", ports[2]);
      kx_calls = 0; ports[23] = 1; d->run(h, BLK);
      CHECK(ports[2] == 5.f && ports[14] == -50.f && kx_calls == 16, "FAV 1 rappele : bass %.1f gate %.0f (%d ecritures)", ports[2], ports[14], kx_calls);
      /* etat de pedalboard : sauver, nouvelle instance SANS fichier, restaurer, rappeler */
      { const LV2_State_Interface *si = d->extension_data(LV2_STATE__interface);
        CHECK(si && si->save(h, st_store, NULL, 0, NULL) == LV2_STATE_SUCCESS && st_size > 64, "state save : %zu octets", st_size);
        d->cleanup(h); defaults(); ports[23] = 2;
        { const LV2_Feature *fl2[] = { &f_map, NULL }; h = d->instantiate(d, FS, "/nonexistent/", fl2); for (int i = 2; i < NP; i++) if (i != 26 && i != 27) d->connect_port(h, i, &ports[i]); d->connect_port(h, 0, inb); d->connect_port(h, 1, outb); d->connect_port(h, 26, inb2); d->connect_port(h, 27, outb2); d->activate(h); }
        CHECK(si->restore(h, st_retrieve, NULL, 0, NULL) == LV2_STATE_SUCCESS, "state restore");
        d->run(h, BLK); ports[23] = 1; d->run(h, BLK);
        CHECK(ports[2] == 0.f, "sans kx le port ne bouge pas (bass %.1f)...", ports[2]);
        g = gain_db(d, h, 60, 0.1); CHECK(g > 3.0, "...mais le son oui : %+.2f dB a 60 Hz (bass +5 restaure)", g);
        d->cleanup(h); }
      /* fichier seul : nouvelle instance avec le chemin du bundle, sans state */
      { defaults(); ports[23] = 2; h = make(d, 2); d->run(h, BLK); ports[23] = 1; d->run(h, BLK);
        CHECK(ports[2] == 5.f, "fichier : FAV 1 survit a une nouvelle instance (bass %.1f)", ports[2]); d->cleanup(h); } }

    /* 7f. HMI : footswitch STORE adresse, valeur / LED / popup */
    { if (system("rm -rf /tmp/finisher-bench-bundle && mkdir -p /tmp/finisher-bench-bundle")) {}
      defaults(); h = make(d, 2); kx_refuse = 0;
      const MOD_HMI_PluginNotification *pn = d->extension_data(MOD_HMI__PluginNotification);
      CHECK(pn != NULL, "extension hmi:PluginNotification exposee");
      int dummy; pn->addressed(h, 24, &dummy, NULL);
      n_led = n_value = n_popup = 0; last_value[0] = 0;
      for (int b2 = 0; b2 < 500; b2++) d->run(h, BLK);               /* 2,7 s */
      CHECK(!strcmp(last_value, "VIDE") && last_led == MOD_HMI_LED_Colour_Off, "favori vide : valeur « %s », LED %d", last_value, last_led);
      CHECK(n_value <= 5 && n_led <= 5, "cadence au repos : %d valeurs, %d LED en 2,7 s", n_value, n_led);
      ports[24] = 1; d->run(h, BLK);
      CHECK(n_popup == 1 && !strcmp(last_title, "FAV 1") && !strcmp(last_body, "RANGE IN 1"), "STORE : popup « %s / %s »", last_title, last_body);
      CHECK(ports[24] == 0.f, "le bouton STORE est revenu a 0 tout seul (kx)");
      int nv = n_value; for (int b2 = 0; b2 < 400; b2++) d->run(h, BLK);   /* 2,1 s : gel */
      CHECK(n_value == nv, "pendant le message : aucune ecriture d'ecran (%d)", n_value - nv);
      CHECK(last_led == MOD_HMI_LED_Colour_Green, "LED verte des le rangement (LED jamais gelee) : %d", last_led);
      for (int b2 = 0; b2 < 300; b2++) d->run(h, BLK);
      CHECK(!strcmp(last_value, "OK"), "apres le message : valeur « %s »", last_value);
      ports[2] = 7; d->run(h, BLK); d->run(h, BLK);
      CHECK(!strcmp(last_value, "MODIF") && last_led == MOD_HMI_LED_Colour_Yellow, "retouche : « %s », LED %d (jaune=6)", last_value, last_led);
      pn->unaddressed(h, 24); nv = n_value; for (int b2 = 0; b2 < 300; b2++) d->run(h, BLK);
      CHECK(n_value == nv, "desadresse : plus rien n'est envoye");
      d->cleanup(h); }

    /* 7g. ENCODEURS NAV / ADJUST : au cran, pages, ecran */
    { if (system("rm -rf /tmp/finisher-bench-bundle && mkdir -p /tmp/finisher-bench-bundle")) {}
      defaults(); h = make(d, 2); kx_refuse = 0;
      const MOD_HMI_PluginNotification *pn = d->extension_data(MOD_HMI__PluginNotification);
      static int dn, da; a_nav = &dn; a_adj = &da;
      MOD_HMI_AddressingInfo info = { 0, 0, "x", 0.f, 1.f, 201 };
      pn->addressed(h, 45, a_nav, &info); pn->addressed(h, 46, a_adj, &info);
      for (int b2 = 0; b2 < 30; b2++) d->run(h, BLK);
      CHECK(!strcmp(nav_lab, "BASS") && !strcmp(nav_val, "IN 1") && !strcmp(nav_uni, "1/19") && fabs(nav_ind) < 1e-3, "NAV au depart : « %s / %s / %s » barre %.2f", nav_lab, nav_val, nav_uni, nav_ind);
      CHECK(!strcmp(adj_lab, "0.0 DB") && !strcmp(adj_val, "BASS") && fabs(adj_ind - 0.5) < 1e-3, "ADJUST au depart : « %s / %s » barre %.2f", adj_lab, adj_val, adj_ind);
      /* un cran = 0.005 (201 pas). 10 crans lents sur ADJUST = +5 dB */
      #define TURN(port, n) do { for (int t_ = 0; t_ < (n); t_++) { ports[port] += 0.005f; d->run(h, BLK); for (int w_ = 0; w_ < 22; w_++) d->run(h, BLK); } } while (0)   /* 23 blocs = 123 ms entre crans */
      #define TURN_FAST(port, n) do { for (int t_ = 0; t_ < (n); t_++) { ports[port] += 0.005f; d->run(h, BLK); for (int w_ = 0; w_ < 3; w_++) d->run(h, BLK); } } while (0)   /* 21 ms */
      TURN(46, 10);
      CHECK(ports[2] == 5.0f && !strcmp(adj_lab, "+5.0 DB"), "10 crans lents : bass %.1f, ecran « %s »", ports[2], adj_lab);
      TURN_FAST(46, 2);
      CHECK(ports[2] >= 7.0f, "coup de poignet : bass %.1f (x5 au second cran rapide)", ports[2]);
      ports[46] -= 0.5f; d->run(h, BLK); float keep = ports[2];     /* saut trop grand pour une main : ignore */
      CHECK(ports[2] == keep, "resynchro : un saut de 0.5 ne bouge rien");
      /* NAV : un cran = reglage suivant ; 19 crans = retour */
      TURN(45, 1); CHECK(!strcmp(nav_lab, "MID") && !strcmp(adj_val, "MID") && !strcmp(nav_uni, "2/19"), "NAV +1 : « %s », ADJUST montre « %s » %s", nav_lab, adj_val, nav_uni);
      TURN(45, 18); CHECK(!strcmp(nav_lab, "BASS"), "anneau : 19 crans ramenent a « %s »", nav_lab);
      /* page PRESET : CANCEL puis GUIT AC ; retour sur CANCEL restaure */
      #define TURN_BACK(port, n) do { for (int t_ = 0; t_ < (n); t_++) { ports[port] -= 0.005f; d->run(h, BLK); for (int w_ = 0; w_ < 22; w_++) d->run(h, BLK); } } while (0)
      TURN_BACK(45, 2);   /* -2 : PAGE_PRESET (18e position) */
      CHECK(!strcmp(nav_lab, "PRESET") && !strcmp(adj_lab, "CANCEL"), "NAV -2 : page « %s », ADJUST « %s »", nav_lab, adj_lab);
      float before = ports[2]; TURN(46, 2);
      CHECK(ports[2] == 1.5f && ports[11] == 1.f && !strcmp(adj_lab, "GUIT AC"), "2 crans : GUIT AC charge (bass %.1f, port preset %.0f, ecran « %s »)", ports[2], ports[11], adj_lab);
      TURN_BACK(46, 2);
      CHECK(ports[2] == before && !strcmp(adj_lab, "CANCEL"), "retour CANCEL : bass %.1f restaure", ports[2]);
      /* page FAVORI : FAV 1 vide ne charge rien ; STORE au pied range dedans */
      TURN(45, 1);
      CHECK(!strcmp(nav_lab, "FAVORI"), "NAV +1 : page « %s »", nav_lab);
      TURN(46, 1); CHECK(ports[23] == 1.f && !strcmp(adj_lab, "FAV 1") && !strcmp(adj_val, "VIDE"), "FAV 1 : port fav %.0f, « %s / %s »", ports[23], adj_lab, adj_val);
      for (int b2 = 0; b2 < 100; b2++) d->run(h, BLK); ports[24] = 1; d->run(h, BLK); d->run(h, BLK);
      for (int b2 = 0; b2 < 700; b2++) d->run(h, BLK);                   /* fin du popup */
      CHECK(!strcmp(adj_val, "OK"), "apres STORE : « %s »", adj_val);
      /* page VOIE : bascule sur IN 2 */
      TURN_BACK(45, 2);
      CHECK(!strcmp(nav_lab, "VOIE"), "NAV -2 : page « %s »", nav_lab);
      TURN(46, 1); CHECK(ports[28] == 2.f && !strcmp(nav_val, "IN 2"), "voie : port input %.0f, NAV « %s »", ports[28], nav_val);
      TURN(45, 3); TURN(46, 4);   /* VOIE -> PRESET -> FAVORI -> BASS (l'anneau boucle) */
      CHECK(ports[29] == 2.0f && ports[2] != 2.0f, "sur IN 2, BASS edite bass2 (%.1f) et pas bass1 (%.1f)", ports[29], ports[2]);
      /* cadence au repos */
      int ns = n_screen; for (int b2 = 0; b2 < 563; b2++) d->run(h, BLK);   /* 3 s */
      CHECK(n_screen - ns <= 30, "ecran au repos : %d envois en 3 s", n_screen - ns);
      d->cleanup(h); }

    /* 7e. DEUX VOIES : independantes, et EDIT INPUT dirige preset / favori */
    { defaults(); h = make(d, 2); d->run(h, BLK);
      /* voie 1 : bass +6, voie 2 plate — un 60 Hz dans chaque entree */
      ports[2] = 6; ports[5] = 0; ports[32] = 0; ports[8] = 20; ports[35] = 20; d->run(h, BLK);
      double ph = 0, pk1 = 0, pk2 = 0;
      for (int b2 = 0; b2 < 200; b2++) { for (int i = 0; i < BLK; i++) { inb[i] = inb2[i] = 0.1f*(float)sin(ph); ph += 2*M_PI*60/FS; } d->run(h, BLK);
        if (b2 > 160) for (int i = 0; i < BLK; i++) { if (fabs(outb[i]) > pk1) pk1 = fabs(outb[i]); if (fabs(outb2[i]) > pk2) pk2 = fabs(outb2[i]); } }
      CHECK(20*log10(pk1/0.1) > 4.5 && fabs(20*log10(pk2/0.1)) < 0.3, "voie 1 %+.2f dB, voie 2 %+.2f dB a 60 Hz", 20*log10(pk1/0.1), 20*log10(pk2/0.1));
      /* preset sur la voie 2 seulement */
      ports[28] = 2; d->run(h, BLK); kx_calls = 0; ports[11] = 8; d->run(h, BLK);
      CHECK(kx_calls == 16 && ports[29] == 3.f && ports[2] == 6.f, "BEATBOX sur IN 2 : bass2 %.1f, bass1 intact %.1f", ports[29], ports[2]);
      /* favori range depuis la voie 2, rappele sur la voie 1 */
      for (int b2 = 0; b2 < 500; b2++) d->run(h, BLK);
      ports[23] = 3; d->run(h, BLK); ports[24] = 1; d->run(h, BLK); ports[24] = 0; d->run(h, BLK);
      ports[28] = 1; ports[23] = 1; d->run(h, BLK); ports[23] = 3; d->run(h, BLK);
      CHECK(ports[2] == 3.f && ports[43] == -50.f && ports[14] == -50.f, "FAV 3 (BEATBOX) rappele sur IN 1 : bass1 %.1f gate1 %.0f", ports[2], ports[14]);
      /* voie 2 muette : sortie a zero, pas de bruit */
      memset(inb2, 0, sizeof inb2); double mx = 0; for (int b2 = 0; b2 < 400; b2++) { d->run(h, BLK); if (b2 > 300) for (int i = 0; i < BLK; i++) if (fabs(outb2[i]) > mx) mx = fabs(outb2[i]); }
      CHECK(mx == 0.0, "voie 2 muette : sortie exactement nulle (%.2e)", mx);
      d->cleanup(h); }

    /* 8. sortie non câblée : pas d'écriture en bloc */
    defaults(); h = make(d, 0); d->connect_port(h, 1, NULL);
    for (int i = 0; i < BLK; i++) inb[i] = 0.5f; d->run(h, BLK); d->cleanup(h);
    CHECK(1, "sortie non cablee survecue");

    /* 9. cadences */
    for (int r = 0; r < 3; r++) {
        double fs2[] = { 44100, 48000, 96000 };
        defaults(); ports[5] = 0; ports[8] = 20;
        LV2_Handle h2 = d->instantiate(d, fs2[r], ".", NULL);
        for (int i = 2; i < NP; i++) if (i != 26 && i != 27) d->connect_port(h2, i, &ports[i]); d->connect_port(h2, 26, inb2); d->connect_port(h2, 27, outb2);
        d->connect_port(h2, 0, inb); d->connect_port(h2, 1, outb); d->activate(h2);
        ports[4] = 6; double sv = FS; (void)sv;
        double ph = 0, peak = 0;
        for (int b = 0; b < 200; b++) { for (int i = 0; i < BLK; i++) { inb[i] = 0.1f*(float)sin(ph); ph += 2*M_PI*11000/fs2[r]; } d->run(h2, BLK); if (b > 160) for (int i = 0; i < BLK; i++) if (fabs(outb[i]) > peak) peak = fabs(outb[i]); }
        double gg = 20*log10(peak/0.1);
        CHECK(gg > 4.0 && gg < 6.5, "treble +6 (11 kHz) a %.0f Hz : %.2f dB", fs2[r], gg);
        d->cleanup(h2);
    }

    printf("%s (%d echecs)\n", fails ? "ECHEC" : "TOUT PASSE", fails);
    return fails != 0;
}

/* FINISHER — la fin de chaîne du pedalboard, pour MOD Dwarf. Deux voies (A et B), six routages, une page dessinée.
 *
 * Une voie : coupe-bas → BASS/MID/TREBLE/BODY → transitoires → 3 bandes compressées (+ dé-esseur sur l'aiguë)
 *            → chaleur → exciteur ×2 → gate → sortie → limiteur à anticipation (64 échantillons)
 * Le routage (port ROUTE) dit qui va où : SPLIT (IN 1 → A → OUT 1, IN 2 → B → OUT 2), CROSS (sorties croisées),
 * MIX (la somme des deux voies sur les deux sorties), LINK (une seule voie stéréo, réglages de A), 1>BOTH (IN 1,
 * voie A, les deux sorties), SERIES (IN 1 → A → B, les deux sorties ; latence double). Un niveau par prise.
 *
 * La page du Dwarf (fin-screen.h) : pied 1 = l'autre page (ROUTE / TONE), pied 2 = MATCH ; trois encodeurs
 * par page. NAV / ADJUST / STORE restent, pour qui les assigne à la main (texte de l'écran d'origine).
 *
 * Ce source est celui du build installé sur le Dwarf le 2026-12-23 (BUILD14), retrouvé à partir du binaire :
 * mêmes sons, mêmes images, mêmes messages, vérifiés au banc différentiel (voir NOTES.md).
 * Sans libm, libc seulement (GLIBC_2.17). C99.
 */
#define _DEFAULT_SOURCE
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <lv2/core/lv2.h>
#include <lv2/urid/urid.h>
#include <lv2/atom/atom.h>
#include <lv2/state/state.h>
#include <lv2/worker/worker.h>
#include "control-input-port-change-request.h"
#include "mod-hmi.h"
#include "fin-screen-types.h"

#ifndef BUILD_TAG
#define BUILD_TAG "FINISHER_BUILD0_NATIVE"
#endif
__attribute__((used)) static const volatile char build_tag[] = "BUILD_TAG=" BUILD_TAG;

/* Deux éditions du même source.
   FIN_FEET 1 : Finisher, une page du Dwarf, ses deux pieds (pied 1 : l'autre page, pied 2 : MATCH).
   FIN_FEET 0 : Finisher Sub, pour une sous-page — les pieds y sont à un autre. Les trois encodeurs font
                tout : le 1 parcourt un seul anneau (les six arrêts de ROUTE, puis les lignes de TONE),
                le 2 règle l'arrêt, le 3 est MAGIC — et SAVE sur la ligne STORE.
   Les ports sont les mêmes dans les deux, dans le même ordre. */
#ifndef FIN_FEET
#define FIN_FEET 1
#endif
#ifndef FIN_ID
#define FIN_ID "finisher"
#endif
#define PLUGIN_URI "http://moddevices.com/plugins/remy/" FIN_ID

enum {
    P_IN = 0, P_OUT,
    P_BASS, P_MID, P_TREBLE,        /* 2,3,4  ±12 dB */
    P_MAGIC,                        /* 5  0..100 % */
    P_COMP, P_BRIGHT,               /* 6,7  0..100 % */
    P_LOWCUT,                       /* 8  20..150 Hz */
    P_OUTPUT,                       /* 9  ±12 dB */
    P_BYPASS,                       /* 10 toggled */
    P_PRESET,                       /* 11 entier 0..N-1, scalePoints */
    P_GR,                           /* 12 sortie : réduction de gain dB */
    P_WARMTH,                       /* 13 0..100 % — harmoniques paires sur le bas */
    P_GATE,                         /* 14 seuil -90..-30 dB (-90 = coupé) */
    P_MIDFREQ,                      /* 15 200..2500 Hz */
    P_ATTACK,                       /* 16 -100..100 % — transient designer */
    P_BODYFREQ,                     /* 17 80..250 Hz */
    P_BODYCUT,                      /* 18 0..12 dB de creux */
    P_DEESS,                        /* 19 0..100 % — dé-esseur sur la bande aiguë */
    P_MATCH,                        /* 20 toggled — bypass à niveau égal */
    P_CEILING,                      /* 21 -6..0 dB — plafond du limiteur */
    P_LATENCY,                      /* 22 sortie : latence en échantillons */
    P_FAV,                          /* 23 entier 1..8 — favori courant */
    P_STORE,                        /* 24 toggled momentané — range les réglages dans le favori courant */
    P_FAVSTATE,                     /* 25 sortie : 0 vide, 1 rangé, 2 modifié depuis */
    P_IN2, P_OUT2,                  /* 26, 27 — deuxième voie audio */
    P_INPUT,                        /* 28 entier 1..2 — voie éditée par PRESET / FAV / STORE */
    P2_BASS, P2_MID, P2_TREBLE, P2_MAGIC, P2_COMP, P2_BRIGHT, P2_LOWCUT, P2_WARMTH, P2_MIDFREQ,
    P2_ATTACK, P2_BODYFREQ, P2_BODYCUT, P2_DEESS, P2_OUTPUT, P2_GATE, P2_CEILING,   /* 29..44 */
    P_NAV, P_ADJUST,                /* 45, 46 — encodeurs : anneau des réglages, et valeur (lus au cran) */
    P_ROUTE,                        /* 47 entier 0..5 — qui va où : SPLIT, CROSS, MIX, LINK, 1>BOTH, SERIES */
    P_IN1_GAIN, P_IN2_GAIN,         /* 48, 49 — niveau de chaque entrée, -24..+12 dB */
    P_OUT1_GAIN, P_OUT2_GAIN,       /* 50, 51 — niveau de chaque sortie, -30..+6 dB */
    P_ENC1, P_ENC2, P_ENC3,         /* 52..54 — les trois encodeurs de la page du Dwarf (lus au cran) */
    P_SW1, P_SW2,                   /* 55, 56 — ses deux pieds */
    P_PN_SHOW,                      /* 57 — afficher le nom de la page */
    P_PN1_0,                        /* 58..73 — le nom de la page, un caractère par port */
    P_PN1_15 = P_PN1_0 + 15,
    N_PORTS
};
#define N_CHAN 2
enum { K_NAV, K_ADJUST, K_ENC1, K_ENC2, K_ENC3, N_KNOB };
enum { PAGE_ROUTE, PAGE_TONE };                  /* les deux pages de l'écran (pied 1 : l'autre) */
#define ROW_STORE   (FIN_FEET ? -1 : 3)           /* sans pieds : la ligne qui range dans un favori */
#define ROW_ITEMS   (FIN_FEET ? 3 : 4)            /* la première des seize lignes de réglage */
#define N_TONE_ROWS (ROW_ITEMS + 16)              /* LANE, PRSET, FAV, (STORE,) puis les seize réglages */
enum { SP_ROUTING, SP_IN1, SP_IN2, SP_OUT1, SP_OUT2, SP_MATCH, SP_TONE };   /* sans pieds : l'anneau de l'encodeur 1 */
#define N_SUB_POS   (SP_TONE + N_TONE_ROWS)
#define N_FAVS 8
#define LOOKAHEAD 64
#define MAX_BLOCK 8192
enum { ROUTE_SPLIT, ROUTE_CROSS, ROUTE_MIX, ROUTE_LINK, ROUTE_BOTH, ROUTE_SERIES, N_ROUTE };
enum { L_IN1, L_IN2, L_OUT1, L_OUT2 };
static const float lvl_min[4] = { -24.f, -24.f, -30.f, -30.f }, lvl_max[4] = { 12.f, 12.f, 6.f, 6.f };

/* ---- ports miroirs (écrits par les préréglages) ---- */
enum { M_BASS, M_MID, M_TREBLE, M_MAGIC, M_COMP, M_BRIGHT, M_LOWCUT, M_WARMTH, M_MIDFREQ, M_ATTACK, M_BODYFREQ, M_BODYCUT, M_DEESS, M_OUTPUT, M_GATE, M_CEILING, N_MIRROR };
static const int mirror_port[N_CHAN][N_MIRROR] = {
    { P_BASS, P_MID, P_TREBLE, P_MAGIC, P_COMP, P_BRIGHT, P_LOWCUT, P_WARMTH, P_MIDFREQ, P_ATTACK, P_BODYFREQ, P_BODYCUT, P_DEESS, P_OUTPUT, P_GATE, P_CEILING },
    { P2_BASS, P2_MID, P2_TREBLE, P2_MAGIC, P2_COMP, P2_BRIGHT, P2_LOWCUT, P2_WARMTH, P2_MIDFREQ, P2_ATTACK, P2_BODYFREQ, P2_BODYCUT, P2_DEESS, P2_OUTPUT, P2_GATE, P2_CEILING } };

/* Anneau de l'encodeur NAV : 16 réglages dans un ordre musical, puis trois pages. Boucle. */
enum { PAGE_INPUT = N_MIRROR, PAGE_PRESET, PAGE_FAV, N_NAV };
static const int ring_item[N_MIRROR] = { M_BASS, M_MID, M_MIDFREQ, M_TREBLE, M_BODYFREQ, M_BODYCUT, M_LOWCUT, M_MAGIC, M_COMP, M_BRIGHT, M_WARMTH, M_ATTACK, M_DEESS, M_OUTPUT, M_GATE, M_CEILING };
typedef struct { const char *name; float min, max, step; const char *unit; } ItemDef;   /* name <= 8 caractères, écran en capitales */
static const ItemDef item_def[N_MIRROR] = {   /* indexé par M_ */
    { "BASS",     -12.f,  12.f, 0.5f,  "DB" }, { "MID",      -12.f,   12.f, 0.5f,  "DB" }, { "TREBLE",  -12.f, 12.f, 0.5f,  "DB" },
    { "MAGIC",      0.f, 100.f, 2.f,   "%"  }, { "COMP",       0.f,  100.f, 2.f,   "%"  }, { "BRIGHT",    0.f, 100.f, 2.f,   "%"  },
    { "LOW CUT",   20.f, 150.f, 5.f,   "HZ" }, { "WARMTH",     0.f,  100.f, 2.f,   "%"  }, { "MID FREQ", 200.f, 2500.f, 25.f, "HZ" },
    { "ATTACK",  -100.f, 100.f, 5.f,   "%"  }, { "BODY FRQ", 80.f,  250.f, 5.f,   "HZ" }, { "BODY CUT",  0.f,  12.f, 0.5f,  "DB" },
    { "DE-ESS",     0.f, 100.f, 5.f,   "%"  }, { "OUTPUT",   -12.f,   12.f, 0.5f,  "DB" }, { "GATE",    -90.f, -30.f, 1.f,   "DB" },
    { "CEILING",   -6.f,   0.f, 0.25f, "DB" } };

typedef struct { const char *name; float v[N_MIRROR]; } Preset;
/* bass mid treble | magic | comp bright lowcut | warmth midfreq | attack bodyfreq bodycut | deess | output gate ceiling */
static const Preset presets[] = {
    { "FLAT",    {  0.0f,  0.0f,  0.0f,   0.f,  0.f,  0.f,  30.f,   0.f,  900.f,   0.f, 110.f, 0.f,   0.f,    0.f,  -90.f, -0.5f } },
    { "AC GTR",  {  1.5f, -2.0f,  2.0f,  60.f, 40.f, 45.f,  60.f,  35.f,  800.f,  10.f, 110.f, 3.f,   0.f,    0.f,  -60.f, -0.5f } },
    { "VOICE",   {  0.0f,  1.5f,  2.5f,  70.f, 55.f, 40.f,  80.f,  25.f, 1500.f, -10.f, 150.f, 0.f,  50.f,    0.f,  -55.f, -0.5f } },
    { "PERC",    {  3.0f, -1.0f,  1.0f,  50.f, 35.f, 30.f,  40.f,  40.f,  600.f,  35.f, 110.f, 0.f,   0.f,    0.f,  -60.f, -0.5f } },
    { "WARM",    {  3.0f,  1.0f, -1.5f,  60.f, 50.f, 15.f,  40.f,  85.f,  500.f, -15.f, 110.f, 0.f,   0.f,    0.f,  -60.f, -0.5f } },
    { "AIR",     { -1.0f,  0.0f,  4.0f,  60.f, 45.f, 70.f,  60.f,  10.f,  900.f,  15.f, 110.f, 0.f,  20.f,    0.f,  -60.f, -0.5f } },
    { "STAGE",   {  2.0f, -1.5f,  2.5f,  80.f, 60.f, 50.f,  70.f,  40.f,  800.f,  10.f, 110.f, 4.f,  20.f,    0.f,  -60.f, -1.0f } },
    /* boucle guitare + percu caisse + basse octavée empilées — à placer APRÈS le looper */
    { "LOOP",    {  1.5f, -2.0f,  2.0f,  70.f, 60.f, 35.f,  60.f,  30.f,  400.f,  25.f, 110.f, 4.f,   0.f,    0.f,  -65.f, -1.0f } },
    /* beatbox : kick plein, caisse claire qui claque, un peu de dé-esseur pour les « ts » */
    { "BEATBOX", {  3.0f, -3.0f,  1.5f,  80.f, 70.f, 30.f,  40.f,  40.f,  500.f,  40.f, 110.f, 0.f,  20.f,    0.f,  -50.f, -1.0f } },
    /* chœurs en boucle : couches fondues, consonnes adoucies, pas de nasalité */
    { "CHOIR",   {  0.0f, -1.5f,  2.0f,  60.f, 65.f, 40.f, 100.f,  20.f, 1200.f, -30.f, 110.f, 0.f,  50.f,    0.f,  -60.f, -1.0f } },
};
#define N_PRESETS ((int)(sizeof(presets)/sizeof(presets[0])))

/* ---------------- maths sans libm ---------------- */
static inline float fabsf_(float x) { return x < 0 ? -x : x; }
static inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }

static float exp2f_(float x)            /* 2^x, x dans ±126 */
{
    x = clampf(x, -126.f, 126.f);
    float fi = (float)(int)x; if (fi > x) fi -= 1.f;
    float f = x - fi;                   /* 0..1 */
    /* polynôme de degré 5 pour 2^f */
    float p = 1.f + f * (0.6931472f + f * (0.2402265f + f * (0.0555041f + f * (0.0096181f + f * 0.0013333f))));
    union { uint32_t u; float f; } b; b.u = (uint32_t)((int)fi + 127) << 23;
    return p * b.f;
}
static float log2f_(float x)            /* x > 0 */
{
    union { float f; uint32_t u; } b; b.f = x;
    int e = (int)((b.u >> 23) & 0xFF) - 127;
    b.u = (b.u & 0x7FFFFF) | 0x3F800000;   /* mantisse dans [1,2) */
    float m = b.f;
    /* log2(m) polynôme, erreur < 1e-4 */
    float p = -3.4436006e-2f * m + 3.1821337e-1f; p = p * m - 1.2315303f;
    p = p * m + 2.5988452f; p = p * m - 3.3241990f; p = p * m + 3.1157899f;
    return (m - 1.f) * p + (float)e;
}
static inline float db2lin(float db) { return exp2f_(db * 0.16609640f); }   /* 10^(db/20) */
static inline float lin2db_pow(float p){ return 3.0102999f * log2f_(p > 1e-20f ? p : 1e-20f); } /* 10 log10(p) */
static float sqrtf_(float x) { if (x <= 0.f) return 0.f; float y = exp2f_(0.5f * log2f_(x)); y = 0.5f*(y + x/y); y = 0.5f*(y + x/y); return y; }
static void sincos_(float x, float *s, float *c)
{
    const float TWO_PI = 6.2831853f, PI = 3.1415927f;
    while (x > PI) x -= TWO_PI;
    while (x < -PI) x += TWO_PI;
    float x2 = x*x;
    *s = x * (1.f - x2*(1.f/6 - x2*(1.f/120 - x2*(1.f/5040 - x2*(1.f/362880 - x2/39916800.f)))));
    *c = 1.f - x2*(0.5f - x2*(1.f/24 - x2*(1.f/720 - x2*(1.f/40320 - x2*(1.f/3628800 - x2/479001600.f)))));
}

/* ---------------- biquad ---------------- */
/* Les coefficients ont une cible (t*) et glissent vers elle sur un bloc : pas de clic en tournant. */
typedef struct { float b0, b1, b2, a1, a2, z1, z2; float tb0, tb1, tb2, ta1, ta2; float db0, db1, db2, da1, da2; int ramp, fresh, active; } Biquad;
static inline float bq_run(Biquad *q, float x)
{
    if (q->ramp > 0) { q->ramp--; q->b0 += q->db0; q->b1 += q->db1; q->b2 += q->db2; q->a1 += q->da1; q->a2 += q->da2;
                       if (q->ramp == 0) { q->b0 = q->tb0; q->b1 = q->tb1; q->b2 = q->tb2; q->a1 = q->ta1; q->a2 = q->ta2; } }
    float y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}
static void bq_set(Biquad *q, float b0, float b1, float b2, float a0, float a1, float a2)
{
    float g = 1.f / a0;
    q->tb0 = b0*g; q->tb1 = b1*g; q->tb2 = b2*g; q->ta1 = a1*g; q->ta2 = a2*g;
    if (!q->fresh) { q->fresh = 1; q->b0 = q->tb0; q->b1 = q->tb1; q->b2 = q->tb2; q->a1 = q->ta1; q->a2 = q->ta2; q->ramp = 0; }
    else q->ramp = -1;   /* « à ramper » au prochain bloc */
}
static inline void bq_arm(Biquad *q, int n)
{
    if (q->ramp != -1) return;
    float k = 1.f / (float)n;
    q->db0 = (q->tb0 - q->b0) * k; q->db1 = (q->tb1 - q->b1) * k; q->db2 = (q->tb2 - q->b2) * k;
    q->da1 = (q->ta1 - q->a1) * k; q->da2 = (q->ta2 - q->a2) * k; q->ramp = n;
}
static void bq_notch_cut(Biquad *q, float fs, float f0, float Q, float cut_dB)   /* cloche négative étroite */
{
    float A = db2lin(-cut_dB * 0.5f), s, c; sincos_(6.2831853f * f0 / fs, &s, &c);
    float alpha = s / (2.f * Q);
    bq_set(q, 1 + alpha*A, -2*c, 1 - alpha*A, 1 + alpha/A, -2*c, 1 - alpha/A);
    q->active = cut_dB > 0.01f;
}
static void bq_bandpass(Biquad *q, float fs, float f0, float Q)   /* gain 0 dB au centre */
{
    float s, c; sincos_(6.2831853f * f0 / fs, &s, &c);
    float alpha = s / (2.f * Q);
    bq_set(q, alpha, 0.f, -alpha, 1 + alpha, -2*c, 1 - alpha);
    q->active = 1;
}
static void bq_lowpass(Biquad *q, float fs, float f0, float Q)
{
    float s, c; sincos_(6.2831853f * f0 / fs, &s, &c);
    float alpha = s / (2.f * Q);
    bq_set(q, (1-c)*0.5f, 1-c, (1-c)*0.5f, 1 + alpha, -2*c, 1 - alpha);
    q->active = 1;
}
static void bq_lowshelf(Biquad *q, float fs, float f0, float dB)
{
    float A = db2lin(dB * 0.5f), s, c; sincos_(6.2831853f * f0 / fs, &s, &c);
    float alpha = s * 0.5f * sqrtf_((A + 1.f/A) * (1.f/0.707f - 1.f) + 2.f);
    float sa = 2.f * sqrtf_(A) * alpha;
    bq_set(q, A*((A+1) - (A-1)*c + sa), 2*A*((A-1) - (A+1)*c), A*((A+1) - (A-1)*c - sa),
              (A+1) + (A-1)*c + sa, -2*((A-1) + (A+1)*c), (A+1) + (A-1)*c - sa);
    q->active = fabsf_(dB) > 0.01f;
}
static void bq_highshelf(Biquad *q, float fs, float f0, float dB)
{
    float A = db2lin(dB * 0.5f), s, c; sincos_(6.2831853f * f0 / fs, &s, &c);
    float alpha = s * 0.5f * sqrtf_((A + 1.f/A) * (1.f/0.707f - 1.f) + 2.f);
    float sa = 2.f * sqrtf_(A) * alpha;
    bq_set(q, A*((A+1) + (A-1)*c + sa), -2*A*((A-1) + (A+1)*c), A*((A+1) + (A-1)*c - sa),
              (A+1) - (A-1)*c + sa, 2*((A-1) - (A+1)*c), (A+1) - (A-1)*c - sa);
    q->active = fabsf_(dB) > 0.01f;
}
static void bq_peak(Biquad *q, float fs, float f0, float Q, float dB)
{
    float A = db2lin(dB * 0.5f), s, c; sincos_(6.2831853f * f0 / fs, &s, &c);
    float alpha = s / (2.f * Q);
    bq_set(q, 1 + alpha*A, -2*c, 1 - alpha*A, 1 + alpha/A, -2*c, 1 - alpha/A);
    q->active = fabsf_(dB) > 0.01f;
}
static void bq_highpass(Biquad *q, float fs, float f0, float Q)
{
    float s, c; sincos_(6.2831853f * f0 / fs, &s, &c);
    float alpha = s / (2.f * Q);
    bq_set(q, (1+c)*0.5f, -(1+c), (1+c)*0.5f, 1 + alpha, -2*c, 1 - alpha);
    q->active = 1;
}

/* ---------------- état ---------------- */
#define N_BANDS 3
typedef struct { float rms, ref_db, gain_db, gain_lin, a_att, a_rel; } BandComp;

/* Tout ce qui appartient à UNE voie audio. Les deux voies sont identiques et indépendantes. */
typedef struct {
    Biquad hp, bass, mid, treble, body, exhp, warmlp;
    Biquad up1, up2, dn1, dn2;
    Biquad lo_lp1, lo_lp2, lo_hp1, lo_hp2;
    Biquad hi_lp1, hi_lp2, hi_hp1, hi_hp2;
    Biquad ap_lp1, ap_lp2, ap_hp1, ap_hp2;
    Biquad ess_bp;

    float warm_mix, warm_dc;
    float gate_th, gate_th_pow, gate_db, gate_lin, gate_peak; int gate_hold;
    BandComp band[N_BANDS];
    float ratio, makeup_lin;
    float ess_env, ess_ref, ess_gain_db, ess_gain_lin, ess_amt;
    float env_fast, env_slow, tr_gain_lin, attack_amt;
    float excite_mix, excite_drive;
    float out_lin, ceiling_lin;

    float dly[LOOKAHEAD]; int dly_pos;
    float chunk_min[8]; float cur_min; int cur_cnt; int chunk_pos;
    float rel[LOOKAHEAD]; double rel_sum; int win_pos;
    float lim_rel_state;

    float m_in, m_out, match_gain;
    float sm_out, sm_makeup, sm_excite, sm_warm, sm_attack;

    float shadow[N_MIRROR], internal[N_MIRROR], pending_left[N_MIRROR], pending_old[N_MIRROR];
    int   quiet_blocks;
} Chan;

typedef struct {
    float *port[N_PORTS];
    float fs;
    float sink;

    Chan ch[N_CHAN];

    /* qui va où, et les quatre niveaux (deux entrées, deux sorties) */
    int   route, prev_route;             /* ROUTE_* ; celui du bloc d'avant */
    float route_port;                    /* ce que le port ROUTE disait : seul son changement compte */
    float lvl_db[4];                     /* IN 1, IN 2, OUT 1, OUT 2, en dB */
    float lvl_lin[4];                    /* le gain appliqué à la fin du dernier bloc : chaque bloc glisse vers la cible */
    float lvl_port[4];                   /* ce que chaque port de niveau disait : seul son changement compte */
    int   match; float match_port;       /* MATCH : l'état, et ce que le port disait */
    float sw_last[2];                    /* les deux pieds, au bloc d'avant */
    int   sw_led[2];                     /* la couleur que chaque pied montre déjà (-1 : inconnue) */
    int   page;                          /* PAGE_ROUTE / PAGE_TONE */
    int   jack;                          /* page ROUTE : la prise visée, 0..3 (IN 1, IN 2, OUT 1, OUT 2) */
    int   tone_row;                      /* page TONE : la ligne visée */
    int   sub_pos;                       /* sans pieds : l'arrêt de l'anneau (page, jack et tone_row en découlent) */
    int   store_idx;                     /* sans pieds, ligne STORE : le favori où ranger */
    float saved_until;                   /* sans pieds : jusqu'à quand la ligne STORE dit SAVED (age_s) */
    int   lane_preset[N_CHAN], lane_fav[N_CHAN];   /* ce que chaque voie a choisi sur la page TONE */
    int   lane_what[N_CHAN];             /* ce qu'elle a chargé en dernier : un préréglage (0..9) ou 100 + un favori */
    float meter[4];
    FinScreen scr;                       /* l'écran dessiné de la page du Dwarf */                      /* crêtes après niveau, qui retombent en 0,3 s : les jauges de l'écran */
    float buf_in[N_CHAN][MAX_BLOCK];     /* les entrées, mises à niveau */
    float buf_fx[N_CHAN][MAX_BLOCK];     /* les voies traitées, avant routage */

    /* constantes de temps communes */
    float a_dc, a_gdec, a_grel; int gate_hold_n;
    float a_rms, a_ref;
    float a_ess_att, a_ess_rel, a_ess_ref;
    float a_tf_att, a_tf_rel, a_ts_att, a_ts_rel;
    float a_sm, a_lim_rel, a_match;

    int   last_preset, last_input;
    int   first_run;

    const LV2_ControlInputPort_Change_Request *kx;

    /* favoris (communs aux deux voies, appliqués à la voie éditée) */
    float fav[N_FAVS][N_MIRROR]; unsigned char fav_used[N_FAVS];
    float file_buf[N_FAVS * N_MIRROR + N_FAVS];
    int   last_fav; float last_store; float age_s;
    char  fav_path[1024];
    LV2_URID_Map *map; LV2_URID urid_favs, urid_chunk;
    LV2_Worker_Schedule *sched;

    /* écran et LED du Dwarf (footswitch STORE) */
    const MOD_HMI_WidgetControl *hmi;
    MOD_HMI_Addressing addr[N_PORTS];
    float hmi_clock, hmi_refresh_at, hmi_popup_until;
    int   hmi_last_state, hmi_last_led, hmi_tick;

    /* encodeurs lus au cran (mécanique d'EQ10 : taille de cran apprise, accélération, pas de recentrage) */
    struct { float last, notch, t_last; int have; } knob[N_KNOB];   /* NAV, ADJUST, puis les trois encodeurs de la page */
    int   nav_pos;                       /* 0..N_NAV-1 */
    int   page_pos;                      /* position dans la page courante (0 = CANCEL) */
    int   page_open;                     /* une page-liste est ouverte, photo prise */
    float page_snap[N_CHAN][N_MIRROR];   /* photo des deux voies à l'entrée d'une page */
    int   page_input_snap;
    /* caches d'affichage des deux encodeurs : [0] NAV, [1] ADJUST */
    char  dsp_label[2][12], dsp_value[2][12], dsp_unit[2][12]; float dsp_ind[2]; int dsp_live[2];
} Finisher;

#define NOTCH_GUESS 0.005f
#define NOTCH_FLOOR 0.0015f
#define RESYNC_JUMP 0.30f
#define MAX_DETENTS 4
#define FAST_S 0.070f
#define FAST_MULT 5

/* Nombre de crans signé depuis la dernière lecture. Un saut trop grand pour une main = resynchro, zéro cran. */
static int knob_detents(Finisher *s, int which, float v, int *fast)
{
    float d = v - s->knob[which].last; *fast = 0;
    if (!s->knob[which].have) { s->knob[which].have = 1; s->knob[which].last = v; return 0; }
    if (d == 0.f) return 0;
    s->knob[which].last = v;
    float ad = fabsf_(d);
    if (ad > RESYNC_JUMP) return 0;
    if (ad < s->knob[which].notch && ad >= NOTCH_FLOOR) s->knob[which].notch = ad;   /* le plus petit saut jamais vu = un cran */
    int n = (int)(ad / s->knob[which].notch + 0.5f); if (n < 1) n = 1; if (n > MAX_DETENTS) n = MAX_DETENTS;
    if (s->hmi_clock - s->knob[which].t_last < FAST_S) *fast = 1;
    s->knob[which].t_last = s->hmi_clock;
    return d > 0 ? n : -n;
}

#define FAV_MAGIC 0x31534E46u   /* 'FNS1' */
typedef struct { uint32_t magic, version, n_favs, n_vals; } FavHeader;

static void fav_serialize(Finisher *s, float *dst)
{
    for (int f = 0; f < N_FAVS; f++) { for (int m = 0; m < N_MIRROR; m++) dst[f * N_MIRROR + m] = s->fav[f][m]; dst[N_FAVS * N_MIRROR + f] = (float)s->fav_used[f]; }
}
static void fav_deserialize(Finisher *s, const float *src, int n_favs, int n_vals)
{
    for (int f = 0; f < N_FAVS && f < n_favs; f++) {
        for (int m = 0; m < N_MIRROR; m++) s->fav[f][m] = m < n_vals ? src[f * n_vals + m] : presets[0].v[m];
        s->fav_used[f] = src[n_favs * n_vals + f] > 0.5f;
    }
}
/* 1 si le fichier était là et a été pris */
static int fav_load_file(Finisher *s, const char *file)
{
    int taken = 0;
    if (!file[0]) return 0;
    FILE *fp = fopen(file, "rb"); if (!fp) return 0;
    FavHeader hd; float buf[N_FAVS * 64 + N_FAVS];
    if (fread(&hd, sizeof hd, 1, fp) == 1 && hd.magic == FAV_MAGIC && hd.n_favs <= N_FAVS && hd.n_vals <= 64) {
        size_t n = (size_t)hd.n_favs * hd.n_vals + hd.n_favs;
        if (fread(buf, sizeof(float), n, fp) == n) { fav_deserialize(s, buf, (int)hd.n_favs, (int)hd.n_vals); taken = 1; }
    }
    fclose(fp);
    return taken;
}
/* ranger les réglages d'une voie dans un favori, et le faire écrire sur le disque (par le worker) */
static void fav_store(Finisher *s, int fv, int lane)
{
    for (int m = 0; m < N_MIRROR; m++) s->fav[fv][m] = s->ch[lane].internal[m];
    s->fav_used[fv] = 1;
    if (s->sched) { fav_serialize(s, s->file_buf); char msg = 1; s->sched->schedule_work(s->sched->handle, 1, &msg); }
}

static void retune(Finisher *s, Chan *c)
{
    float fs = s->fs;
    float magic = clampf(c->internal[M_MAGIC], 0.f, 100.f) * 0.01f;
    bq_highpass(&c->hp, fs, clampf(c->internal[M_LOWCUT], 20.f, 150.f), 0.707f);
    bq_lowshelf (&c->bass,   fs, 120.f, clampf(c->internal[M_BASS],   -12.f, 12.f));
    bq_peak     (&c->mid,    fs, clampf(c->internal[M_MIDFREQ], 200.f, 2500.f), 0.7f, clampf(c->internal[M_MID], -12.f, 12.f));
    bq_highshelf(&c->treble, fs, 6000.f, clampf(c->internal[M_TREBLE], -12.f, 12.f));
    bq_notch_cut(&c->body,   fs, clampf(c->internal[M_BODYFREQ], 80.f, 250.f), 4.f, clampf(c->internal[M_BODYCUT], 0.f, 12.f));

    float comp = clampf(c->internal[M_COMP], 0.f, 100.f) * 0.01f * magic;
    c->ratio = 1.f + 1.0f * comp;
    c->makeup_lin = db2lin(2.f * comp);

    float br = clampf(c->internal[M_BRIGHT], 0.f, 100.f) * 0.01f * magic;
    c->excite_mix = 0.45f * br;
    c->excite_drive = 1.f + 7.f * br;

    float w = clampf(c->internal[M_WARMTH], 0.f, 100.f) * 0.01f * magic;
    c->warm_mix = 1.2f * w;

    c->attack_amt = clampf(c->internal[M_ATTACK], -100.f, 100.f) * 0.01f;
    c->ess_amt = clampf(c->internal[M_DEESS], 0.f, 100.f) * 0.01f;

    float gt = clampf(c->internal[M_GATE], -90.f, -30.f);
    c->gate_th = gt <= -89.f ? -1000.f : gt;
    c->gate_th_pow = exp2f_((c->gate_th + 3.f) * 0.33219281f);

    c->out_lin = db2lin(clampf(c->internal[M_OUTPUT], -12.f, 12.f));
    c->ceiling_lin = db2lin(clampf(c->internal[M_CEILING], -6.f, 0.f));
}

static float tc(float fs, float sec) { return 1.f - exp2f_(-1.4427f / (sec * fs)); }

static void lr4(Biquad *lp1, Biquad *lp2, Biquad *hp1, Biquad *hp2, float fs, float fc)
{
    bq_lowpass(lp1, fs, fc, 0.7071f); bq_lowpass(lp2, fs, fc, 0.7071f);
    bq_highpass(hp1, fs, fc, 0.7071f); bq_highpass(hp2, fs, fc, 0.7071f);
}

static void chan_init(Finisher *s, Chan *c)
{
    float fs = s->fs;
    c->band[0].a_att = tc(fs, 0.080f); c->band[0].a_rel = tc(fs, 0.600f);
    c->band[1].a_att = tc(fs, 0.050f); c->band[1].a_rel = tc(fs, 0.400f);
    c->band[2].a_att = tc(fs, 0.030f); c->band[2].a_rel = tc(fs, 0.300f);
    for (int b = 0; b < N_BANDS; b++) { c->band[b].ref_db = -30.f; c->band[b].gain_lin = 1.f; }
    c->ess_gain_lin = 1.f; c->tr_gain_lin = 1.f; c->gate_lin = 1.f;
    lr4(&c->lo_lp1, &c->lo_lp2, &c->lo_hp1, &c->lo_hp2, fs, 200.f);
    lr4(&c->hi_lp1, &c->hi_lp2, &c->hi_hp1, &c->hi_hp2, fs, 3000.f);
    lr4(&c->ap_lp1, &c->ap_lp2, &c->ap_hp1, &c->ap_hp2, fs, 3000.f);
    bq_bandpass(&c->ess_bp, fs, 6500.f, 1.2f);
    c->ess_ref = 1e-4f;
    bq_highpass(&c->exhp, fs, 3000.f, 0.707f);
    bq_lowpass(&c->warmlp, fs, 1200.f, 0.707f);
    bq_lowpass(&c->up1, 2*fs, 0.42f*fs, 0.5412f); bq_lowpass(&c->up2, 2*fs, 0.42f*fs, 1.3066f);
    bq_lowpass(&c->dn1, 2*fs, 0.42f*fs, 0.5412f); bq_lowpass(&c->dn2, 2*fs, 0.42f*fs, 1.3066f);
    c->gate_th = -1000.f;
    c->sm_out = 1.f; c->sm_makeup = 1.f;
    c->lim_rel_state = 1.f; c->ceiling_lin = db2lin(-0.5f);
    for (int i = 0; i < LOOKAHEAD; i++) c->rel[i] = 1.f;
    for (int i = 0; i < 8; i++) c->chunk_min[i] = 1.f;
    c->cur_min = 1.f; c->rel_sum = (double)LOOKAHEAD;
    c->match_gain = 1.f;
}

static LV2_Handle instantiate(const LV2_Descriptor *d, double rate, const char *path, const LV2_Feature *const *features)
{
    Finisher *s = (Finisher *)calloc(1, sizeof(Finisher));
    if (!s) return NULL;
    s->fs = (float)rate;
    for (int i = 0; i < N_PORTS; i++) s->port[i] = &s->sink;
    for (int i = 0; features && features[i]; i++) {
        if (!strcmp(features[i]->URI, LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI))
            s->kx = (const LV2_ControlInputPort_Change_Request *)features[i]->data;
        else if (!strcmp(features[i]->URI, LV2_URID__map)) s->map = (LV2_URID_Map *)features[i]->data;
        else if (!strcmp(features[i]->URI, LV2_WORKER__schedule)) s->sched = (LV2_Worker_Schedule *)features[i]->data;
        else if (!strcmp(features[i]->URI, MOD_HMI__WidgetControl)) s->hmi = (const MOD_HMI_WidgetControl *)features[i]->data;
        else if (!strcmp(features[i]->URI, ALABS_HMI__WidgetDraw) && features[i]->data) {
            const ALABS_HMI_WidgetDraw *wd = (const ALABS_HMI_WidgetDraw *)features[i]->data;
            if (wd->size >= ALABS_HMI_WIDGETDRAW_SIZE_BASE && wd->draw_bitmap) s->scr.draw = wd;
        }
    }
    s->hmi_last_state = -1; s->hmi_last_led = -1; s->hmi_popup_until = -1.f;
    for (int k = 0; k < N_KNOB; k++) { s->knob[k].notch = NOTCH_GUESS; s->knob[k].t_last = -1.f; }
    s->dsp_ind[0] = s->dsp_ind[1] = -1.f;
    if (s->map) { s->urid_favs = s->map->map(s->map->handle, PLUGIN_URI "#favs"); s->urid_chunk = s->map->map(s->map->handle, LV2_ATOM__Chunk); }
    if (path && strlen(path) < sizeof(s->fav_path) - 24) {
        size_t l = strlen(path);
        memcpy(s->fav_path, path, l);
        if (l && path[l-1] != '/') s->fav_path[l++] = '/';
        memcpy(s->fav_path + l, FIN_ID "-favs.bin", sizeof(FIN_ID "-favs.bin"));
    }
    for (int f = 0; f < N_FAVS; f++) for (int m = 0; m < N_MIRROR; m++) s->fav[f][m] = presets[0].v[m];
    if (!fav_load_file(s, s->fav_path) && !FIN_FEET && s->fav_path[0]) {
        /* sans pieds, au premier démarrage : les favoris de Finisher, s'il est installé à côté. Lus, jamais écrits. */
        char other[1100];
        snprintf(other, sizeof other, "%s", s->fav_path);
        char *leaf = strstr(other, FIN_ID ".lv2/" FIN_ID "-favs.bin");
        if (leaf && !leaf[sizeof(FIN_ID ".lv2/" FIN_ID "-favs.bin") - 1]) {
            snprintf(leaf, sizeof other - (size_t)(leaf - other), "finisher.lv2/finisher-favs.bin");
            fav_load_file(s, other);
        }
    }

    float fs = s->fs;
    s->a_rms = tc(fs, 0.020f);  s->a_ref = tc(fs, 2.0f);
    s->a_ess_att = tc(fs, 0.001f); s->a_ess_rel = tc(fs, 0.060f); s->a_ess_ref = tc(fs, 0.300f);
    s->a_dc = tc(fs, 0.016f); s->a_gdec = tc(fs, 0.030f); s->a_grel = tc(fs, 0.150f);
    s->gate_hold_n = (int)(0.060f * fs);
    s->a_tf_att = tc(fs, 0.0005f); s->a_tf_rel = tc(fs, 0.040f);
    s->a_ts_att = tc(fs, 0.020f);  s->a_ts_rel = tc(fs, 0.040f);
    s->a_sm = tc(fs, 0.005f); s->a_lim_rel = tc(fs, 0.080f); s->a_match = tc(fs, 3.0f);
    for (int k = 0; k < N_CHAN; k++) chan_init(s, &s->ch[k]);
    s->last_preset = -1; s->last_fav = -1; s->last_input = -1;
    for (int i = 0; i < 4; i++) s->lvl_lin[i] = 1.f;
    s->lane_what[0] = s->lane_what[1] = -1;       /* rien de chargé encore */
    s->first_run = 1;
    return s;
}

static void connect_port(LV2_Handle h, uint32_t i, void *data)
{
    Finisher *s = (Finisher *)h;
    if (i < N_PORTS) s->port[i] = data ? (float *)data : &s->sink;
}

static void bq_clear(Biquad *q) { q->z1 = q->z2 = 0; }
static void chan_reset(Chan *c)
{
    Biquad *all[] = { &c->hp, &c->bass, &c->mid, &c->treble, &c->body, &c->exhp, &c->warmlp,
        &c->up1, &c->up2, &c->dn1, &c->dn2, &c->lo_lp1, &c->lo_lp2, &c->lo_hp1, &c->lo_hp2,
        &c->hi_lp1, &c->hi_lp2, &c->hi_hp1, &c->hi_hp2, &c->ap_lp1, &c->ap_lp2, &c->ap_hp1, &c->ap_hp2, &c->ess_bp };
    for (unsigned i = 0; i < sizeof(all)/sizeof(all[0]); i++) bq_clear(all[i]);
    for (int b = 0; b < N_BANDS; b++) { c->band[b].rms = 0; c->band[b].gain_db = 0; c->band[b].ref_db = -30.f; c->band[b].gain_lin = 1.f; }
    c->ess_gain_lin = 1.f; c->tr_gain_lin = 1.f; c->gate_lin = 1.f;
    c->warm_dc = 0; c->gate_peak = 0; c->gate_db = 0; c->gate_hold = 0;
    c->env_fast = c->env_slow = 0;
    c->ess_env = 0; c->ess_ref = 1e-4f; c->ess_gain_db = 0;
    memset(c->dly, 0, sizeof c->dly); c->dly_pos = 0;
    for (int i = 0; i < LOOKAHEAD; i++) c->rel[i] = 1.f;
    for (int i = 0; i < 8; i++) c->chunk_min[i] = 1.f;
    c->cur_min = 1.f; c->cur_cnt = 0; c->chunk_pos = 0;
    c->rel_sum = (double)LOOKAHEAD; c->win_pos = 0; c->lim_rel_state = 1.f;
    c->m_in = c->m_out = 0; c->match_gain = 1.f; c->quiet_blocks = 0;
}
static void activate(LV2_Handle h) { Finisher *s = (Finisher *)h; for (int k = 0; k < N_CHAN; k++) chan_reset(&s->ch[k]); }

/* Écrit un jeu de valeurs dans les ports de la voie k par l'extension kx ; sans elle le son change
 * quand même et les ports du host restent périmés jusqu'au prochain geste. */
static void push_values(Finisher *s, int k, const float *vals)
{
    Chan *c = &s->ch[k];
    for (int m = 0; m < N_MIRROR; m++) {
        float v = vals[m]; int pi = mirror_port[k][m];
        c->internal[m] = v;
        if (s->kx && s->kx->request_change && s->kx->request_change(s->kx->handle, (uint32_t)pi, v) == LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS) {
            c->pending_old[m] = *s->port[pi]; c->shadow[m] = v; c->pending_left[m] = 1.0f;
        } else { c->shadow[m] = *s->port[pi]; c->pending_left[m] = 0.f; }
    }
}

/* Écrit UN réglage de la voie k : son d'abord, port du host ensuite (kx), comme push_values pour un seul m. */
static void set_item(Finisher *s, int k, int m, float v)
{
    Chan *c = &s->ch[k]; int pi = mirror_port[k][m];
    v = clampf(v, item_def[m].min, item_def[m].max);
    c->internal[m] = v;
    if (s->kx && s->kx->request_change && s->kx->request_change(s->kx->handle, (uint32_t)pi, v) == LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS) {
        c->pending_old[m] = *s->port[pi]; c->shadow[m] = v; c->pending_left[m] = 1.0f;
    } else { c->shadow[m] = *s->port[pi]; c->pending_left[m] = 0.f; }
}
static void request_port(Finisher *s, int pi, float v)
{
    if (s->kx && s->kx->request_change) s->kx->request_change(s->kx->handle, (uint32_t)pi, v);
}
static void fmt_value(char *out, size_t n, int m, float v)
{
    const ItemDef *d = &item_def[m];
    if (!strcmp(d->unit, "DB")) { int t = (int)(fabsf_(v) * 10.f + 0.5f); snprintf(out, n, "%s%d.%d DB", v < -0.05f ? "-" : (v > 0.05f ? "+" : ""), t / 10, t % 10); }
    else if (!strcmp(d->unit, "%")) snprintf(out, n, "%d %%", (int)(v + (v < 0 ? -0.5f : 0.5f)));
    else snprintf(out, n, "%d HZ", (int)(v + 0.5f));
}

static inline float excite2x(Chan *c, float h, float drive, float inv_drive)
{
    float y = 0.f;
    for (int k = 0; k < 2; k++) {
        float u = k == 0 ? 2.f * h : 0.f;
        u = bq_run(&c->up2, bq_run(&c->up1, u));
        float hf = u * drive;
        float sat = hf / (1.f + fabsf_(hf));
        float dist = (hf - sat) * inv_drive;
        dist = bq_run(&c->dn2, bq_run(&c->dn1, dist));
        if (k == 0) y = dist;
    }
    return y;
}

#define DEC 4
static inline float band_comp(BandComp *b, float x, float a_rms, float a_ref, float ratio_k, int calc)
{
    b->rms += (x * x - b->rms) * a_rms;
    if (calc) {
        float lvl = lin2db_pow(b->rms);
        if (lvl > -60.f) b->ref_db += (lvl - b->ref_db) * a_ref * DEC;
        float over = lvl - (b->ref_db + 6.f);
        float target = over > 0.f ? -over * ratio_k : 0.f;
        if (target < -6.f) target = -6.f;
        float a = target < b->gain_db ? b->a_att : b->a_rel;
        b->gain_db += (target - b->gain_db) * (1.f - (1.f - a) * (1.f - a) * (1.f - a) * (1.f - a));
        b->gain_lin = db2lin(b->gain_db);
    }
    return b->gain_lin;
}

static inline float limiter(Finisher *s, Chan *c, float x)
{
    float a = fabsf_(x);
    float greq = a > c->ceiling_lin ? c->ceiling_lin / a : 1.f;
    int wp = c->win_pos;
    if (greq < c->cur_min) c->cur_min = greq;
    if (++c->cur_cnt == 8) { c->chunk_min[c->chunk_pos] = c->cur_min; c->chunk_pos = (c->chunk_pos + 1) & 7; c->cur_min = 1.f; c->cur_cnt = 0; }
    float mn = c->cur_min;
    for (int i = 0; i < 8; i++) if (c->chunk_min[i] < mn) mn = c->chunk_min[i];
    c->lim_rel_state += (1.f - c->lim_rel_state) * s->a_lim_rel;
    if (mn < c->lim_rel_state) c->lim_rel_state = mn;
    float r = c->lim_rel_state;
    c->rel_sum += (double)r - (double)c->rel[wp];
    c->rel[wp] = r;
    float g = (float)(c->rel_sum * (1.0 / LOOKAHEAD));
    if (g > 1.f) g = 1.f;
    c->win_pos = (wp + 1 == LOOKAHEAD) ? 0 : wp + 1;
    float delayed = c->dly[c->dly_pos];
    c->dly[c->dly_pos] = x;
    c->dly_pos = (c->dly_pos + 1 == LOOKAHEAD) ? 0 : c->dly_pos + 1;
    return clampf(delayed * g, -1.f, 1.f);
}

/* Une voie complète sur un bloc. Renvoie la réduction de gain minimale (dB). */
static float chan_run(Finisher *s, Chan *c, const float *in, float *out, uint32_t n, int bypass, int match)
{
    const float dt = (float)n / s->fs;

    if (bypass) {
        if (match) {
            float g = c->m_in > 1e-10f ? c->m_out / c->m_in : 1.f;
            g = clampf(g, 0.0625f, 16.f);
            float target = exp2f_(0.5f * log2f_(g));
            c->match_gain += (target - c->match_gain) * 0.05f;
        }
        for (uint32_t i = 0; i < n; i++) {
            float d = c->dly[c->dly_pos];
            c->dly[c->dly_pos] = in[i];
            c->dly_pos = (c->dly_pos + 1 == LOOKAHEAD) ? 0 : c->dly_pos + 1;
            out[i] = match ? d * c->match_gain : d;
        }
        return 0.f;
    }
    c->match_gain = 1.f;

    /* voie muette depuis longtemps (entrée non câblée) : rien à calculer */
    { float pk = 0.f; for (uint32_t i = 0; i < n; i++) { float a = fabsf_(in[i]); if (a > pk) pk = a; }
      if (pk < 1e-7f) { if (c->quiet_blocks < 1000) c->quiet_blocks++; } else c->quiet_blocks = 0;
      if (c->quiet_blocks > 200) { memset(out, 0, n * sizeof(float)); return 0.f; } }

    const float a_rms = s->a_rms, a_ref = s->a_ref, a_sm = s->a_sm;
    const float ratio_k = 1.f - 1.f / c->ratio;
    const int comp_on = c->ratio > 1.001f;
    const int ex_on = c->excite_mix > 1e-4f || c->sm_excite > 1e-4f;
    const int warm_on = c->warm_mix > 1e-4f || c->sm_warm > 1e-4f;
    const int tr_on = fabsf_(c->attack_amt) > 1e-3f || fabsf_(c->sm_attack) > 1e-3f;
    const int ess_on = c->ess_amt > 1e-3f;
    const int gate_on = c->gate_th > -999.f;
    const float inv_drive = 1.f / c->excite_drive, drive = c->excite_drive;
    const float ess_thr_off = 6.f - 14.f * c->ess_amt;
    float gr_min = 0.f;
    float acc_in = 0.f, acc_out = 0.f;

    for (uint32_t i = 0; i < n; i++) {
        const int calc = (i & (DEC - 1)) == 0;
        c->sm_out    += (c->out_lin    - c->sm_out)    * a_sm;
        c->sm_makeup += (c->makeup_lin - c->sm_makeup) * a_sm;
        c->sm_excite += (c->excite_mix - c->sm_excite) * a_sm;
        c->sm_warm   += (c->warm_mix   - c->sm_warm)   * a_sm;
        c->sm_attack += (c->attack_amt - c->sm_attack) * a_sm;

        float x = in[i];
        acc_in += x * x;
        x = bq_run(&c->hp, x);
        x = bq_run(&c->bass, x);
        x = bq_run(&c->mid, x);
        x = bq_run(&c->treble, x);
        x = bq_run(&c->body, x);

        if (tr_on) {
            float a = fabsf_(x);
            c->env_fast += (a - c->env_fast) * (a > c->env_fast ? s->a_tf_att : s->a_tf_rel);
            c->env_slow += (a - c->env_slow) * (a > c->env_slow ? s->a_ts_att : s->a_ts_rel);
            if (calc) {
                float diff = lin2db_pow(c->env_fast * c->env_fast + 1e-12f) - lin2db_pow(c->env_slow * c->env_slow + 1e-12f);
                diff -= 3.f;
                if (diff < 0.f) diff = 0.f;
                if (diff > 12.f) diff = 12.f;
                c->tr_gain_lin = db2lin(c->sm_attack * diff * 0.5f);
            }
            x *= c->tr_gain_lin;
        }

        if (comp_on || ess_on) {
            float lo = bq_run(&c->lo_lp2, bq_run(&c->lo_lp1, x));
            float rest = bq_run(&c->lo_hp2, bq_run(&c->lo_hp1, x));
            float mdb = bq_run(&c->hi_lp2, bq_run(&c->hi_lp1, rest));
            float hi = bq_run(&c->hi_hp2, bq_run(&c->hi_hp1, rest));
            lo = bq_run(&c->ap_lp2, bq_run(&c->ap_lp1, lo)) + bq_run(&c->ap_hp2, bq_run(&c->ap_hp1, lo));

            if (comp_on) {
                lo  *= band_comp(&c->band[0], lo,  a_rms, a_ref, ratio_k, calc);
                mdb *= band_comp(&c->band[1], mdb, a_rms, a_ref, ratio_k, calc);
                hi  *= band_comp(&c->band[2], hi,  a_rms, a_ref, ratio_k, calc);
                if (calc) { float gm = c->band[0].gain_db; if (c->band[1].gain_db < gm) gm = c->band[1].gain_db; if (c->band[2].gain_db < gm) gm = c->band[2].gain_db;
                            if (gm < gr_min) gr_min = gm; }
            }
            if (ess_on) {
                float e = bq_run(&c->ess_bp, hi);
                c->ess_env += (e * e - c->ess_env) * (e * e > c->ess_env ? s->a_ess_att : s->a_ess_rel);
                float mref = x * x;
                c->ess_ref += (mref - c->ess_ref) * s->a_ess_ref;
                if (calc) {
                    float ess_db = lin2db_pow(c->ess_env), ref_db = lin2db_pow(c->ess_ref > 1e-5f ? c->ess_ref : 1e-5f);
                    float over = ess_db - (ref_db + ess_thr_off);
                    float target = over > 0.f ? -over * 0.8f : 0.f;
                    if (target < -12.f) target = -12.f;
                    float a = target < c->ess_gain_db ? s->a_ess_att : s->a_ess_rel;
                    c->ess_gain_db += (target - c->ess_gain_db) * (1.f - (1.f - a) * (1.f - a) * (1.f - a) * (1.f - a));
                    c->ess_gain_lin = db2lin(c->ess_gain_db);
                }
                hi *= c->ess_gain_lin;
            }
            x = (lo + mdb + hi) * c->sm_makeup;
        }

        if (warm_on) {
            float xl = bq_run(&c->warmlp, x);
            float t = xl * xl;
            c->warm_dc += (t - c->warm_dc) * s->a_dc;
            x += c->sm_warm * (t - c->warm_dc);
        }

        if (ex_on) {
            float hf = bq_run(&c->exhp, x);
            x += c->sm_excite * excite2x(c, hf, drive, inv_drive);
        }

        if (gate_on) {
            float a = fabsf_(x);
            if (a > c->gate_peak) c->gate_peak = a; else c->gate_peak += (a - c->gate_peak) * s->a_gdec;
            float pk2 = c->gate_peak * c->gate_peak;
            if (pk2 >= c->gate_th_pow) { c->gate_db = 0.f; c->gate_lin = 1.f; c->gate_hold = s->gate_hold_n; }
            else if (c->gate_hold > 0) c->gate_hold--;
            else if (calc) {
                float lvl = lin2db_pow(pk2) - 3.f;
                float target = (lvl - c->gate_th) * 2.f; if (target < -40.f) target = -40.f;
                float ag = s->a_grel;
                c->gate_db += (target - c->gate_db) * (1.f - (1.f - ag) * (1.f - ag) * (1.f - ag) * (1.f - ag));
                c->gate_lin = db2lin(c->gate_db);
            }
            if (c->gate_db < -0.01f) x *= c->gate_lin;
        }

        float y = limiter(s, c, x * c->sm_out);
        acc_out += y * y;
        out[i] = y;
    }
    { float k = 1.f - exp2f_(-1.4427f * dt / 3.0f);
      c->m_in  += (acc_in  / (float)n - c->m_in)  * k;
      c->m_out += (acc_out / (float)n - c->m_out) * k; }
    return gr_min;
}

#include "fin-screen.h"

static void run(LV2_Handle h, uint32_t n)
{
    Finisher *s = (Finisher *)h;
    if (n > MAX_BLOCK) n = MAX_BLOCK;
    if (n == 0) return;
    const float dt = (float)n / s->fs;
    int changed[N_CHAN] = { 0, 0 };

    int snap = s->first_run;
    if (s->first_run) {
        s->first_run = 0;
        for (int k = 0; k < N_CHAN; k++) { Chan *c = &s->ch[k];
            for (int m = 0; m < N_MIRROR; m++) { c->internal[m] = c->shadow[m] = *s->port[mirror_port[k][m]]; c->pending_left[m] = 0.f; }
            changed[k] = 1; }
        s->last_preset = (int)(*s->port[P_PRESET] + 0.5f);
    }

    /* voie éditée par PRESET / FAV / STORE */
    int ki = (int)(*s->port[P_INPUT] + 0.5f) - 1; if (ki < 0) ki = 0; if (ki >= N_CHAN) ki = N_CHAN - 1;
    s->last_input = ki;

    int p = (int)(*s->port[P_PRESET] + 0.5f);
    if (p != s->last_preset) {
        s->last_preset = p;
        if (p >= 0 && p < N_PRESETS) { push_values(s, ki, presets[p].v); changed[ki] = 1; s->lane_preset[ki] = p; s->lane_what[ki] = p; }
    }

    int fv = (int)(*s->port[P_FAV] + 0.5f) - 1; if (fv < 0) fv = 0; if (fv >= N_FAVS) fv = N_FAVS - 1;
    if (snap) { s->last_fav = fv; s->last_store = *s->port[P_STORE]; }
    if (fv != s->last_fav) {
        s->last_fav = fv; s->lane_fav[ki] = fv;
        if (s->fav_used[fv]) { push_values(s, ki, s->fav[fv]); changed[ki] = 1; s->lane_what[ki] = 100 + fv; }
    }
    s->age_s += dt;
    if (*s->port[P_STORE] != s->last_store) {
        s->last_store = *s->port[P_STORE];
        if (s->last_store > 0.5f && s->age_s > 2.f) {
            fav_store(s, fv, ki);
            if (s->hmi && s->addr[P_STORE] && s->hmi->popup_message && (s->hmi->size == 0 || s->hmi->size >= MOD_HMI_WIDGETCONTROL_SIZE_POPUP_MESSAGE)) {
                char title[12], body[12];
                snprintf(title, sizeof title, "FAV %d", fv + 1);
                snprintf(body, sizeof body, "STORED IN %d", ki + 1);          /* court, en capitales, sans saut de ligne */
                s->hmi->popup_message(s->hmi->handle, s->addr[P_STORE], MOD_HMI_Popup_Style_Normal, title, body);
                s->hmi_popup_until = s->hmi_clock + 3.f;                    /* plus rien vers l'écran pendant le message */
            }
            /* le bouton de l'interface web revient tout seul : un vrai poussoir */
            if (s->kx && s->kx->request_change) s->kx->request_change(s->kx->handle, P_STORE, 0.f);
        }
    }

    /* ROUTE : le port n'est repris que lorsqu'il change (les pieds et l'écran le changent aussi) */
    if (*s->port[P_ROUTE] != s->route_port) {
        s->route_port = *s->port[P_ROUTE];
        int r = (int)(s->route_port + 0.5f); if (r > N_ROUTE - 1) r = N_ROUTE - 1; if (r < 0) r = 0;
        s->route = r;
    }

    /* ---- encodeurs NAV / ADJUST ---- */
    s->hmi_clock += dt;
    {
        int fast, dn = knob_detents(s, 0, *s->port[P_NAV], &fast);
        if (snap) dn = 0;
        if (dn) {
            int was_page = s->nav_pos >= N_MIRROR;
            s->nav_pos = ((s->nav_pos + dn) % N_NAV + N_NAV) % N_NAV;       /* anneau qui boucle, jamais accéléré */
            int is_page = s->nav_pos >= N_MIRROR;
            if (is_page && (!was_page || !s->page_open)) {                    /* entrée sur une page : photo, position CANCEL */
                for (int k = 0; k < N_CHAN; k++) for (int m = 0; m < N_MIRROR; m++) s->page_snap[k][m] = s->ch[k].internal[m];
                s->page_input_snap = ki; s->page_open = 1; s->page_pos = 0;
            } else if (is_page && was_page) { s->page_pos = 0; }             /* page suivante : même photo, curseur sur CANCEL */
            if (!is_page) s->page_open = 0;
        }
        int da = knob_detents(s, 1, *s->port[P_ADJUST], &fast);
        if (snap) da = 0;
        if (da) {
            if (s->nav_pos < N_MIRROR) {                                      /* un réglage : au cran, ×5 au coup de poignet */
                int m = ring_item[s->nav_pos];
                float step = item_def[m].step * (fast ? FAST_MULT : 1);
                set_item(s, ki, m, s->ch[ki].internal[m] + da * step);
                changed[ki] = 1;
            } else if (s->nav_pos == PAGE_INPUT) {                           /* bascule de voie : écrit le port EDIT INPUT */
                int nk = ki + (da > 0 ? 1 : -1); if (nk < 0) nk = 0; if (nk >= N_CHAN) nk = N_CHAN - 1;
                if (nk != ki) request_port(s, P_INPUT, (float)(nk + 1));
            } else if (s->nav_pos == PAGE_PRESET) {                          /* 0 = CANCEL, 1..N = presets ; chaque cran charge aussitôt */
                int np = s->page_pos + (da > 0 ? 1 : -1); if (np < 0) np = 0; if (np > N_PRESETS) np = N_PRESETS;
                if (np != s->page_pos) {
                    s->page_pos = np;
                    if (np == 0) { push_values(s, ki, s->page_snap[ki]); }
                    else { push_values(s, ki, presets[np - 1].v); s->last_preset = np - 1; request_port(s, P_PRESET, (float)(np - 1)); }
                    changed[ki] = 1;
                }
            } else {                                                          /* PAGE_FAV : 0 = CANCEL, 1..8 = favoris (vides : rien) */
                int nf = s->page_pos + (da > 0 ? 1 : -1); if (nf < 0) nf = 0; if (nf > N_FAVS) nf = N_FAVS;
                if (nf != s->page_pos) {
                    s->page_pos = nf;
                    if (nf == 0) { push_values(s, ki, s->page_snap[ki]); changed[ki] = 1; }
                    else { s->last_fav = nf - 1; fv = nf - 1; request_port(s, P_FAV, (float)nf);
                           if (s->fav_used[nf - 1]) { push_values(s, ki, s->fav[nf - 1]); changed[ki] = 1; } }
                }
            }
        }
    }

    /* ---- les quatre niveaux et MATCH : un port n'est repris que lorsqu'il change ---- */
    {
        static const int lvl_of[4] = { P_IN1_GAIN, P_IN2_GAIN, P_OUT1_GAIN, P_OUT2_GAIN };
        for (int i = 0; i < 4; i++) {
            const float v = *s->port[lvl_of[i]];
            if (snap || v != s->lvl_port[i]) { s->lvl_port[i] = v; s->lvl_db[i] = clampf(v, lvl_min[i], lvl_max[i]); }
        }
        const float mv = *s->port[P_MATCH];
        if (snap || mv != s->match_port) { s->match_port = mv; s->match = mv > 0.5f; }
    }

    /* ---- la page du Dwarf : deux pieds, trois encodeurs ---- */
    {
        const float f1 = *s->port[P_SW1], f2 = *s->port[P_SW2];
        if (!snap) {
            if (f1 > 0.5f && !(s->sw_last[0] > 0.5f)) {                                  /* pied 1 : l'autre page */
                if (FIN_FEET) s->page = !s->page;
                else s->sub_pos = s->sub_pos < SP_TONE ? SP_TONE : SP_ROUTING;           /* sans pieds, s'il est assigné quand même */
            }
            if (f2 > 0.5f && !(s->sw_last[1] > 0.5f)) {                                  /* pied 2 : MATCH */
                s->match = !s->match;
                request_port(s, P_MATCH, s->match ? 1.f : 0.f);
            }
        }
        s->sw_last[0] = f1; s->sw_last[1] = f2;

        int fast1, fast2, fast3;
        int d1 = knob_detents(s, K_ENC1, *s->port[P_ENC1], &fast1);
        int d2 = knob_detents(s, K_ENC2, *s->port[P_ENC2], &fast2);
        int d3 = knob_detents(s, K_ENC3, *s->port[P_ENC3], &fast3);
        if (snap) d1 = d2 = d3 = 0;
        const int lane = s->route == ROUTE_LINK ? 0 : ki;                               /* en LINK, une seule voie se règle */
        /* qui tourne quoi sur ROUTE. Avec les pieds : 1 le routage, 2 la prise, 3 son niveau.
           Sans : le 1 a déjà choisi l'arrêt, et c'est le 2 qui règle ce qu'il y trouve. */
        int turn_route = d1, turn_jack = d2, turn_level = d3, fast_level = fast3, turn_match = 0;
        if (!FIN_FEET) {
            if (d1) {                                                                    /* 1 : l'anneau, d'un bout à l'autre */
                int np = s->sub_pos + d1; if (np > N_SUB_POS - 1) np = N_SUB_POS - 1; if (np < 0) np = 0;
                if (np != s->sub_pos && np == SP_TONE + ROW_STORE) s->store_idx = s->lane_fav[lane];   /* STORE s'ouvre sur le favori en main */
                s->sub_pos = np;
            }
            s->page = s->sub_pos < SP_TONE ? PAGE_ROUTE : PAGE_TONE;
            s->jack = s->sub_pos >= SP_IN1 && s->sub_pos <= SP_OUT2 ? s->sub_pos - SP_IN1 : -1;
            s->tone_row = s->sub_pos < SP_TONE ? 0 : s->sub_pos - SP_TONE;
            turn_route = s->sub_pos == SP_ROUTING ? d2 : 0;
            turn_jack = 0;
            turn_level = s->jack >= 0 ? d2 : 0; fast_level = fast2;
            turn_match = s->sub_pos == SP_MATCH ? d2 : 0;
            d1 = 0;
        }
        if (s->page == PAGE_ROUTE) {
            if (turn_route) {                                                            /* le routage, un pas par geste */
                int r = s->route + (turn_route > 0 ? 1 : -1); if (r > N_ROUTE - 1) r = N_ROUTE - 1; if (r < 0) r = 0;
                if (r != s->route) { s->route = r; request_port(s, P_ROUTE, (float)r); }
            }
            if (turn_jack) {                                                             /* la prise */
                int j = s->jack + (turn_jack > 0 ? 1 : -1); if (j > 3) j = 3; if (j < 0) j = 0;
                s->jack = j;
            }
            if (turn_level) {                                                            /* son niveau, par demi-dB (x4 au coup de poignet) */
                static const int lvl_of[4] = { P_IN1_GAIN, P_IN2_GAIN, P_OUT1_GAIN, P_OUT2_GAIN };
                const int j = s->jack;
                float step = (float)turn_level * 0.5f; if (fast_level) step *= 4.f;
                float v = s->lvl_db[j] + step;
                v = (float)(int)(v + v + (v < 0.f ? -0.5f : 0.5f)) * 0.5f;
                if (!(v < lvl_min[j])) { if (v > lvl_max[j]) v = lvl_max[j]; } else v = lvl_min[j];
                if (v != s->lvl_db[j]) { s->lvl_db[j] = v; request_port(s, lvl_of[j], v); }
            }
            if (turn_match && (turn_match > 0) != s->match) {                            /* sans pieds : MATCH, à droite ON */
                s->match = turn_match > 0;
                request_port(s, P_MATCH, s->match ? 1.f : 0.f);
            }
        } else {
            if (d1) {                                                                    /* 1 : la ligne */
                int r = s->tone_row + d1; if (r > N_TONE_ROWS - 1) r = N_TONE_ROWS - 1; if (r < 0) r = 0;
                s->tone_row = r;
            }
            if (d2) {                                                                    /* 2 : sa valeur */
                const int row = s->tone_row;
                if (row == 0) {                                                          /* LANE : la voie réglée (fixe en LINK) */
                    const int nk = d2 > 0 ? 1 : 0;
                    if (s->route != ROUTE_LINK && nk != ki) request_port(s, P_INPUT, (float)(nk + 1));
                } else if (row == 1) {                                                   /* PRSET : chaque cran charge */
                    int np = s->lane_preset[lane] + (d2 > 0 ? 1 : -1); if (np > N_PRESETS - 1) np = N_PRESETS - 1; if (np < 0) np = 0;
                    if (np != s->lane_preset[lane] || s->lane_what[lane] != np) {
                        s->lane_preset[lane] = np; s->lane_what[lane] = np;
                        push_values(s, lane, presets[np].v); changed[lane] = 1;
                        if (lane == ki) { s->last_preset = np; request_port(s, P_PRESET, (float)np); }
                    }
                } else if (row == 2) {                                                   /* FAV : chaque cran charge, s'il y a quelque chose */
                    int nf = s->lane_fav[lane] + (d2 < 1 ? -1 : 1); if (nf > N_FAVS - 1) nf = N_FAVS - 1; if (nf < 0) nf = 0;
                    s->lane_fav[lane] = nf;
                    if (s->fav_used[nf]) { push_values(s, lane, s->fav[nf]); s->lane_what[lane] = 100 + nf; changed[lane] = 1; }
                    if (lane == ki) { s->last_fav = nf; request_port(s, P_FAV, (float)(nf + 1)); fv = nf; }
                } else if (row == ROW_STORE) {                                           /* STORE : où ranger ; rien ne se charge, rien ne s'écrit */
                    int nf = s->store_idx + (d2 > 0 ? 1 : -1); if (nf > N_FAVS - 1) nf = N_FAVS - 1; if (nf < 0) nf = 0;
                    s->store_idx = nf;
                } else {                                                                 /* un réglage : au cran, x5 au coup de poignet */
                    const int m = ring_item[row - ROW_ITEMS];
                    float step = (float)d2 * item_def[m].step; if (fast2) step *= 5.f;
                    set_item(s, lane, m, s->ch[lane].internal[m] + step); changed[lane] = 1;
                }
            }
            if (d3 && s->tone_row == ROW_STORE) {                                        /* 3 sur STORE : SAVE. Le favori écrit devient celui de la voie */
                const int nf = s->store_idx;
                fav_store(s, nf, lane);
                s->lane_fav[lane] = nf; s->lane_what[lane] = 100 + nf;
                if (lane == ki) { s->last_fav = nf; request_port(s, P_FAV, (float)(nf + 1)); fv = nf; }
                s->saved_until = s->age_s + 1.5f;
            } else if (d3) {                                                             /* 3 : MAGIC, toujours sous la main */
                float step = (float)d3; step = step + step; if (fast3) step *= 5.f;
                set_item(s, lane, M_MAGIC, s->ch[lane].internal[M_MAGIC] + step); changed[lane] = 1;
            }
        }
    }

    for (int k = 0; k < N_CHAN; k++) { Chan *c = &s->ch[k];
        for (int m = 0; m < N_MIRROR; m++) {
            float v = *s->port[mirror_port[k][m]];
            if (v != c->shadow[m]) {
                if (c->pending_left[m] > 0.f && v == c->pending_old[m]) {
                    c->pending_left[m] -= dt; if (c->pending_left[m] > 0.f) continue;
                }
                c->pending_left[m] = 0.f;
                c->shadow[m] = v; c->internal[m] = v; changed[k] = 1;
            } else c->pending_left[m] = 0.f;
        }
    }
    /* LINK : la voie 2 prend les réglages de la voie 1 (ses ports gardent les siens, repris en quittant LINK) */
    if (s->route == ROUTE_LINK) {
        if (s->prev_route != ROUTE_LINK) changed[1] = 1;
        for (int m = 0; m < N_MIRROR; m++)
            if (s->ch[1].internal[m] != s->ch[0].internal[m]) { s->ch[1].internal[m] = s->ch[0].internal[m]; changed[1] = 1; }
    } else if (s->prev_route == ROUTE_LINK) {
        for (int m = 0; m < N_MIRROR; m++) s->ch[1].shadow[m] = s->ch[1].internal[m] = *s->port[mirror_port[1][m]];
        changed[1] = 1;
    }
    for (int k = 0; k < N_CHAN; k++) { Chan *c = &s->ch[k];
        if (changed[k]) {
            retune(s, c);
            if (snap) { c->sm_out = c->out_lin; c->sm_makeup = c->makeup_lin; c->sm_excite = c->excite_mix; c->sm_warm = c->warm_mix; c->sm_attack = c->attack_amt; }
        }
        bq_arm(&c->hp, n); bq_arm(&c->bass, n); bq_arm(&c->mid, n); bq_arm(&c->treble, n); bq_arm(&c->body, n);
    }

    *s->port[P_LATENCY] = (float)(s->route == ROUTE_SERIES ? 2 * LOOKAHEAD : LOOKAHEAD);   /* en série, les deux anticipations s'ajoutent */
    s->prev_route = s->route;
    { int fs_ = 0; const Chan *c = &s->ch[ki];
      if (s->fav_used[fv]) { fs_ = 1; for (int m = 0; m < N_MIRROR; m++) if (s->fav[fv][m] != c->internal[m]) { fs_ = 2; break; } }
      *s->port[P_FAVSTATE] = (float)fs_;

      /* footswitch STORE : ligne de valeur = état du favori, LED = couleur de l'état */
      s->hmi_tick = s->hmi_clock >= s->hmi_refresh_at;              /* une fois par seconde : réaffirmer la LED, oublier les caches de texte */
      if (s->hmi_tick) s->hmi_refresh_at = s->hmi_clock + 1.f;
      if (s->hmi && s->addr[P_STORE]) {
          int led = fs_ == 1 ? MOD_HMI_LED_Colour_Green : (fs_ == 2 ? MOD_HMI_LED_Colour_Blue : MOD_HMI_LED_Colour_Off);   /* vert rangé, bleu modifié */
          int tick = s->hmi_tick;
          if (s->hmi->set_led_with_brightness && (led != s->hmi_last_led || tick)) {   /* LED : autre matériel, jamais gelée */
              s->hmi->set_led_with_brightness(s->hmi->handle, s->addr[P_STORE], (MOD_HMI_LED_Colour)led,
                                              led == MOD_HMI_LED_Colour_Off ? MOD_HMI_LED_Brightness_None : MOD_HMI_LED_Brightness_Mid);
              s->hmi_last_led = led;
          }
          if (s->hmi_popup_until >= 0.f && s->hmi_clock < s->hmi_popup_until) { /* message plein écran en cours : silence */ }
          else {
              if (s->hmi_popup_until >= 0.f) { s->hmi_popup_until = -1.f; s->hmi_last_state = -1; }   /* expiré : tout réécrire */
              if (s->hmi->set_value && (fs_ != s->hmi_last_state || tick)) {
                  s->hmi->set_value(s->hmi->handle, s->addr[P_STORE], fs_ == 1 ? "OK" : (fs_ == 2 ? "EDITED" : "EMPTY"));
                  s->hmi_last_state = fs_;
              }
          }
      } }

    /* ---- écran des encodeurs NAV et ADJUST : envoi différentiel, cache oublié chaque seconde, silence pendant un popup ---- */
    if (s->hmi && (s->addr[P_NAV] || s->addr[P_ADJUST]) && !(s->hmi_popup_until >= 0.f && s->hmi_clock < s->hmi_popup_until)) {
        char lab[2][12], val[2][12], uni[2][12]; float ind[2];
        int fs_ = (int)*s->port[P_FAVSTATE];
        /* NAV : quoi, pour quelle voie, où dans l'anneau */
        if (s->nav_pos < N_MIRROR) snprintf(lab[0], 12, "%s", item_def[ring_item[s->nav_pos]].name);
        else snprintf(lab[0], 12, "%s", s->nav_pos == PAGE_INPUT ? "LANE" : (s->nav_pos == PAGE_PRESET ? "PRESET" : "FAV"));
        snprintf(val[0], 12, "IN %d", ki + 1);
        snprintf(uni[0], 12, "%d/%d", s->nav_pos + 1, N_NAV);
        ind[0] = (float)s->nav_pos / (float)(N_NAV - 1);
        /* ADJUST : la valeur en grand, le nom en dessous, la voie en unité, la barre = la course */
        if (s->nav_pos < N_MIRROR) {
            int m = ring_item[s->nav_pos]; float v = s->ch[ki].internal[m];
            fmt_value(lab[1], 12, m, v);
            snprintf(val[1], 12, "%s", item_def[m].name);
            snprintf(uni[1], 12, "IN %d", ki + 1);
            ind[1] = (v - item_def[m].min) / (item_def[m].max - item_def[m].min);
        } else if (s->nav_pos == PAGE_INPUT) {
            snprintf(lab[1], 12, "IN %d", ki + 1); snprintf(val[1], 12, "LANE"); snprintf(uni[1], 12, "%s", ki == 0 ? "GUITAR" : "VOICE");
            ind[1] = ki ? 1.f : 0.f;
        } else if (s->nav_pos == PAGE_PRESET) {
            snprintf(lab[1], 12, "%s", s->page_pos == 0 ? "CANCEL" : presets[s->page_pos - 1].name);
            snprintf(val[1], 12, "PRESET"); snprintf(uni[1], 12, "IN %d", ki + 1);
            ind[1] = (float)s->page_pos / (float)N_PRESETS;
        } else {
            if (s->page_pos == 0) { snprintf(lab[1], 12, "CANCEL"); snprintf(val[1], 12, "FAV"); }
            else { snprintf(lab[1], 12, "FAV %d", s->page_pos); snprintf(val[1], 12, "%s", !s->fav_used[s->page_pos - 1] ? "EMPTY" : (fs_ == 2 ? "EDITED" : "OK")); }
            snprintf(uni[1], 12, "IN %d", ki + 1);
            ind[1] = (float)s->page_pos / (float)N_FAVS;
        }
        int tick = s->hmi_tick;
        int sent = 0; const int port_of[2] = { P_NAV, P_ADJUST };
        for (int w = 0; w < 2 && sent < 6; w++) {
            if (!s->addr[port_of[w]]) { s->dsp_live[w] = 0; continue; }
            if (!s->dsp_live[w] || tick) { s->dsp_label[w][0] = s->dsp_value[w][0] = s->dsp_unit[w][0] = 0; s->dsp_ind[w] = -1.f; s->dsp_live[w] = 1; }
            if (s->hmi->set_label && strcmp(lab[w], s->dsp_label[w])) { s->hmi->set_label(s->hmi->handle, s->addr[port_of[w]], lab[w]); strcpy(s->dsp_label[w], lab[w]); sent++; }
            if (s->hmi->set_value && strcmp(val[w], s->dsp_value[w])) { s->hmi->set_value(s->hmi->handle, s->addr[port_of[w]], val[w]); strcpy(s->dsp_value[w], val[w]); sent++; }
            if (s->hmi->set_unit  && strcmp(uni[w], s->dsp_unit[w]))  { s->hmi->set_unit(s->hmi->handle, s->addr[port_of[w]], uni[w]);  strcpy(s->dsp_unit[w], uni[w]);  sent++; }
            if (s->hmi->set_indicator && fabsf_(ind[w] - s->dsp_ind[w]) > 0.002f) { s->hmi->set_indicator(s->hmi->handle, s->addr[port_of[w]], clampf(ind[w], 0.f, 1.f)); s->dsp_ind[w] = ind[w]; sent++; }
        }
    }

    /* ---- le son : niveaux d'entrée, les deux voies, le routage, niveaux de sortie ---- */
    const float bypass_v = *s->port[P_BYPASS];
    const int bypass = bypass_v > 0.5f, match = s->match;
    const float *ins[N_CHAN] = { s->port[P_IN], s->port[P_IN2] };
    float *outs[N_CHAN] = { s->port[P_OUT], s->port[P_OUT2] };
    float want[4], peak[4] = { 0.f, 0.f, 0.f, 0.f };
    for (int i = 0; i < 4; i++) want[i] = s->lvl_db[i] == 0.f ? 1.f : db2lin(s->lvl_db[i]);

    for (int k = 0; k < N_CHAN; k++) {                       /* les entrées : niveau glissé sur le bloc, crête relevée */
        float *d = s->buf_in[k];
        if (ins[k] == &s->sink) memset(d, 0, (size_t)n * sizeof(float));
        else {
            float g = s->lvl_lin[k], pk = 0.f; const float step = (want[k] - g) / (float)n;
            for (uint32_t i = 0; i < n; i++) {
                g += step;
                float y = g * ins[k][i]; d[i] = y;
                if (y < 0.f) y = -y;
                if (y > pk) pk = y;
            }
            peak[k] = pk;
        }
        s->lvl_lin[k] = want[k];
    }

    float gr = chan_run(s, &s->ch[0], s->buf_in[0], s->buf_fx[0], n, bypass, match);
    if (!(gr < 0.f)) gr = 0.f;
    const float *src[N_CHAN][2] = { { s->buf_fx[0], NULL }, { s->buf_fx[1], NULL } };
    if (s->route == ROUTE_SERIES) {                          /* la voie 2 reprend la sortie de la voie 1 */
        float g = chan_run(s, &s->ch[1], s->buf_fx[0], s->buf_fx[1], n, bypass, match);
        if (g < gr) gr = g;
        src[0][0] = src[1][0] = s->buf_fx[1];
    } else if (s->route == ROUTE_BOTH) {                     /* la voie 1 seule, vers les deux sorties */
        src[1][0] = s->buf_fx[0];
    } else {
        float g = chan_run(s, &s->ch[1], s->buf_in[1], s->buf_fx[1], n, bypass, match);
        if (g < gr) gr = g;
        if (s->route == ROUTE_CROSS) { src[0][0] = s->buf_fx[1]; src[1][0] = s->buf_fx[0]; }
        else if (s->route == ROUTE_MIX) { src[0][1] = s->buf_fx[1]; src[1][1] = s->buf_fx[0]; }
    }
    for (int k = 0; k < N_CHAN; k++) {                       /* les sorties : niveau glissé, écrêtage à ±1 hors bypass, crête */
        float g = s->lvl_lin[2 + k], pk = 0.f; const float step = (want[2 + k] - g) / (float)n;
        if (outs[k] != &s->sink) {
            const float *a = src[k][0], *b2 = src[k][1];
            for (uint32_t i = 0; i < n; i++) {
                g += step;
                float y = (b2 ? a[i] + b2[i] : a[i]) * g;
                if (!(bypass_v > 0.5f)) { if (y < -1.f) y = -1.f; else if (y > 1.f) y = 1.f; }
                outs[k][i] = y;
                if (y < 0.f) y = -y;
                if (y > pk) pk = y;
            }
            peak[2 + k] = pk;
        }
        s->lvl_lin[2 + k] = want[2 + k];
    }
    {   /* les jauges : la crête du bloc, ou l'ancienne qui retombe */
        const float fall = exp2f_(dt * -1.4427f / 0.3f);
        for (int i = 0; i < 4; i++) { const float m = s->meter[i] * fall; s->meter[i] = peak[i] > m ? peak[i] : m; }
    }
    /* les LED des deux pieds : bleu pour celui qui change de page, vert pour MATCH en service */
    if (s->hmi && s->hmi->set_led_with_brightness) {
        const int col[2] = { MOD_HMI_LED_Colour_Blue, s->match ? MOD_HMI_LED_Colour_Green : MOD_HMI_LED_Colour_Off };
        for (int k = 0; k < 2; k++) {
            if (!s->addr[P_SW1 + k]) { s->sw_led[k] = -1; continue; }
            if (col[k] != s->sw_led[k] || s->hmi_tick)
                s->hmi->set_led_with_brightness(s->hmi->handle, s->addr[P_SW1 + k], (MOD_HMI_LED_Colour)col[k],
                                                col[k] ? MOD_HMI_LED_Brightness_Mid : MOD_HMI_LED_Brightness_None);
            s->sw_led[k] = col[k];
        }
    }
    *s->port[P_GR] = gr;
    fs_name_ports(&s->scr, s);
    fs_tick(&s->scr, s, ki, dt);
}

static void cleanup(LV2_Handle h) { free(h); }

/* ---- worker : écriture du fichier hors du thread audio, .tmp puis rename ---- */
static LV2_Worker_Status work(LV2_Handle h, LV2_Worker_Respond_Function respond, LV2_Worker_Respond_Handle rh, uint32_t size, const void *data)
{
    Finisher *s = (Finisher *)h; (void)respond; (void)rh; (void)size; (void)data;
    if (!s->fav_path[0]) return LV2_WORKER_SUCCESS;
    char tmp[1040]; snprintf(tmp, sizeof tmp, "%s.tmp", s->fav_path);
    FILE *fp = fopen(tmp, "wb"); if (!fp) return LV2_WORKER_ERR_UNKNOWN;
    FavHeader hd = { FAV_MAGIC, 1, N_FAVS, N_MIRROR };
    int ok = fwrite(&hd, sizeof hd, 1, fp) == 1 && fwrite(s->file_buf, sizeof(float), N_FAVS * N_MIRROR + N_FAVS, fp) == N_FAVS * N_MIRROR + N_FAVS;
    fclose(fp);
    if (ok) rename(tmp, s->fav_path); else remove(tmp);
    return LV2_WORKER_SUCCESS;
}
static LV2_Worker_Status work_response(LV2_Handle h, uint32_t size, const void *data) { (void)h; (void)size; (void)data; return LV2_WORKER_SUCCESS; }
static const LV2_Worker_Interface worker_iface = { work, work_response, NULL };

/* ---- state : les favoris voyagent aussi avec la pedalboard et les snapshots ---- */
static LV2_State_Status state_save(LV2_Handle h, LV2_State_Store_Function store, LV2_State_Handle sh, uint32_t flags, const LV2_Feature *const *f)
{
    Finisher *s = (Finisher *)h; (void)flags; (void)f;
    if (!s->map) return LV2_STATE_ERR_NO_FEATURE;
    float buf[N_FAVS * N_MIRROR + N_FAVS]; fav_serialize(s, buf);
    unsigned char blob[sizeof(FavHeader) + sizeof buf];
    FavHeader hd = { FAV_MAGIC, 1, N_FAVS, N_MIRROR };
    memcpy(blob, &hd, sizeof hd); memcpy(blob + sizeof hd, buf, sizeof buf);
    return store(sh, s->urid_favs, blob, sizeof blob, s->urid_chunk, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
}
static LV2_State_Status state_restore(LV2_Handle h, LV2_State_Retrieve_Function retrieve, LV2_State_Handle sh, uint32_t flags, const LV2_Feature *const *f)
{
    Finisher *s = (Finisher *)h; (void)flags; (void)f;
    if (!s->map) return LV2_STATE_ERR_NO_FEATURE;
    size_t size; uint32_t type, fl;
    const unsigned char *blob = (const unsigned char *)retrieve(sh, s->urid_favs, &size, &type, &fl);
    if (!blob || type != s->urid_chunk || size < sizeof(FavHeader)) return LV2_STATE_SUCCESS;
    FavHeader hd; memcpy(&hd, blob, sizeof hd);
    if (hd.magic != FAV_MAGIC || hd.n_favs > N_FAVS || hd.n_vals > 64) return LV2_STATE_SUCCESS;
    size_t need = sizeof hd + ((size_t)hd.n_favs * hd.n_vals + hd.n_favs) * sizeof(float);
    if (size < need) return LV2_STATE_SUCCESS;
    float buf[N_FAVS * 64 + N_FAVS]; memcpy(buf, blob + sizeof hd, need - sizeof hd);
    fav_deserialize(s, buf, (int)hd.n_favs, (int)hd.n_vals);
    return LV2_STATE_SUCCESS;
}
static const LV2_State_Interface state_iface = { state_save, state_restore };

static void hmi_addressed(LV2_Handle h, uint32_t index, MOD_HMI_Addressing a, const MOD_HMI_AddressingInfo *info)
{
    Finisher *s = (Finisher *)h;                     /* caps/flags valent souvent 0 sur le Dwarf : on ne s'y fie pas */
    if (index < N_PORTS) { s->addr[index] = a; s->hmi_last_state = -1; s->hmi_last_led = -1; s->dsp_live[0] = s->dsp_live[1] = 0; }
    const int knob = index == P_NAV ? K_NAV : index == P_ADJUST ? K_ADJUST
                   : (index >= P_ENC1 && index <= P_ENC3) ? K_ENC1 + (int)(index - P_ENC1) : -1;
    if (info && info->steps > 1 && knob >= 0) {      /* taille de cran connue : pas besoin de l'apprendre */
        float notch = 1.f / (float)(info->steps - 1); if (notch < NOTCH_FLOOR) notch = NOTCH_FLOOR;
        s->knob[knob].notch = notch;
    } else if (index == P_SW1 || index == P_SW2) s->sw_led[index - P_SW1] = -1;   /* sa LED est à redire */
}
static void hmi_unaddressed(LV2_Handle h, uint32_t index)
{
    Finisher *s = (Finisher *)h;
    if (index < N_PORTS) s->addr[index] = NULL;
}
static const MOD_HMI_PluginNotification hmi_iface = { hmi_addressed, hmi_unaddressed };

static void widget_shown(LV2_Handle h, const char *symbol, ALABS_HMI_Widget w, const ALABS_HMI_WidgetArea *area)
{
    Finisher *s = (Finisher *)h;
    if (symbol && !strcmp(symbol, FS_SYMBOL)) fs_shown(&s->scr, w, area);
}
static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget w) { fs_hidden(&((Finisher *)h)->scr, w); }
static const ALABS_HMI_WidgetNotification widget_iface = { sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden };

static const void *extension_data(const char *uri)
{
    if (!strcmp(uri, MOD_HMI__PluginNotification)) return &hmi_iface;
    if (!strcmp(uri, ALABS_HMI__WidgetNotification)) return &widget_iface;
    if (!strcmp(uri, LV2_WORKER__interface)) return &worker_iface;
    if (!strcmp(uri, LV2_STATE__interface)) return &state_iface;
    return NULL;
}

static const LV2_Descriptor desc = { PLUGIN_URI, instantiate, connect_port, activate, run, NULL, cleanup, extension_data };

LV2_SYMBOL_EXPORT const LV2_Descriptor *lv2_descriptor(uint32_t i) { return i == 0 ? &desc : NULL; }

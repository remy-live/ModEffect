/* eq-learn.h -- LEARN: the equaliser listens, and proposes a curve.
 *
 * Thirty seconds of playing are measured, band by band (ten filters an octave apart on the INPUT, before the EQ);
 * the silences do not count. What was heard is compared with a target - the balance between the bands
 * that is aimed at - and the proposal is what brings one to the other:
 *
 *     level[b]      how loud band b was, against the average of the bands that carried sound
 *     deviation[b]  level[b] minus the target's: too much of that band (+), too little (-)
 *     gain[b]       -LEARN_STRENGTH x deviation, never beyond +-LEARN_MAX_DB, a little smoothed over its
 *                   neighbours, then shifted as a whole so that the proposal is as loud as the curve it
 *                   replaces - BEFORE and AFTER are compared at the same level, or the louder one always
 *                   wins. So a curve is read by its SHAPE: one band too strong shows as that band left
 *                   where it is and the others raised, as much as by a cut.
 *
 * The target is one of two written here (GUITAR, VOICE - reasoned from the usual long-term spectra of a
 * strummed acoustic guitar and of a sung voice, NOT measured on this player's instruments), or the
 * player's own: a sound he liked, listened to the same way and kept (MY REF, one per input).
 * Nothing here knows the plugin: the gestures and the picture are in plugin.c and eq-screen.h.
 * Included by plugin.c after Curve and the band tables.
 */
#ifndef EQ_LEARN_H
#define EQ_LEARN_H
#include "sub-math.h"

#define LEARN_S          30.0      /* of sound, not of clock */
#define LEARN_GATE_MS    1.0e-6    /* a block under -60 dB is a silence */
#define LEARN_FLOOR_DB   45.0f     /* a band this far under the loudest carried nothing worth correcting */
#define LEARN_STRENGTH   0.7f      /* how much of the deviation is corrected */
#define LEARN_MAX_DB     6.0f
#define LEARN_Q          1.4f      /* the proposal's bands are an octave wide */
#define LEARN_NONE     (-99.0f)

enum { LEARN_IDLE = 0, LEARN_LISTEN, LEARN_COMPARE };
enum { TGT_GUITAR = 0, TGT_VOICE, TGT_MINE, TGT_SET, N_TGT };   /* TGT_SET: listen, and keep what was heard as MY REF */

/* octave-band levels, dB against the strongest: 31 Hz .. 16 kHz */
static const float learn_target[2][N_BANDS] = {
    { -30.f, -14.f, -3.f,  0.f, -3.f, -7.f, -11.f, -15.f, -20.f, -28.f },   /* a strummed acoustic guitar */
    { -40.f, -25.f, -8.f, -2.f,  0.f, -3.f,  -8.f, -12.f, -18.f, -28.f },   /* a sung voice, close microphone */
};

#define REF_MAGIC 0x45515246u      /* 'EQRF' */
typedef struct {
    uint32_t magic;
    int32_t  have[N_IN];
    float    db[N_IN][N_BANDS];    /* level[] as it was heard; LEARN_NONE where there was nothing */
} Ref;

/* A band's filter: LEARN_ORDER identical band-passes in a row (0 dB at the centre; b1 = 0, b2 = -b0). One
   alone lets through too much of the neighbours - a sine an octave away only 7 dB down, which bends the
   picture of a steep spectrum; three bring it 22 dB down. */
#define LEARN_ORDER 3
typedef struct { double b0, a1, a2, z1[LEARN_ORDER], z2[LEARN_ORDER]; } LearnBp;

typedef struct {
    int     stage, target, in, side, waiting;
    double  heard_s, count;
    double  sum[N_BANDS];
    LearnBp bp[N_BANDS];
    float   level[N_BANDS];
    Curve   before, after;
} Learn;

static void learn_begin(Learn* l, const float* sinw, const float* cosw)
{
    l->heard_s = 0.0; l->count = 0.0; l->waiting = 1;
    for (int b = 0; b < N_BANDS; ++b) {
        const double alpha = (double)sinw[b] / (2.0 * 1.41), a0 = 1.0 + alpha;
        l->bp[b].b0 = alpha / a0; l->bp[b].a1 = -2.0 * (double)cosw[b] / a0; l->bp[b].a2 = (1.0 - alpha) / a0;
        memset(l->bp[b].z1, 0, sizeof l->bp[b].z1); memset(l->bp[b].z2, 0, sizeof l->bp[b].z2);
        l->sum[b] = 0.0; l->level[b] = LEARN_NONE;
    }
}

/* level[] from what has been heard so far */
static void learn_levels(Learn* l, const int* usable)
{
    float db[N_BANDS], top = -300.f, mean = 0.f;
    int n = 0;
    for (int b = 0; b < N_BANDS; ++b) {
        db[b] = (usable[b] && l->count > 0.0) ? (float)sm_db_pow(l->sum[b] / l->count) : -300.f;
        if (db[b] > top) top = db[b];
    }
    for (int b = 0; b < N_BANDS; ++b) if (db[b] > top - LEARN_FLOOR_DB && top > -200.f) { mean += db[b]; ++n; }
    for (int b = 0; b < N_BANDS; ++b)
        l->level[b] = (n && db[b] > top - LEARN_FLOOR_DB) ? db[b] - mean / (float)n : LEARN_NONE;
}

/* a block of the input. The filters always run; a silent block is not added up. Returns the seconds heard. */
static double learn_feed(Learn* l, const float* in, uint32_t n, double sr, const int* usable)
{
    double block[N_BANDS] = { 0 }, ms = 0.0;
    for (uint32_t i = 0; i < n; ++i) {
        const double x = (double)in[i];
        ms += x * x;
        for (int b = 0; b < N_BANDS; ++b) {
            LearnBp* f = &l->bp[b];
            double v = x;
            for (int k = 0; k < LEARN_ORDER; ++k) {
                const double y = f->b0 * v + f->z1[k];
                f->z1[k] = -f->a1 * y + f->z2[k];
                f->z2[k] = -f->b0 * v - f->a2 * y;
                v = y;
            }
            block[b] += v * v;
        }
    }
    l->waiting = !(ms / (double)n > LEARN_GATE_MS);
    if (!l->waiting) {
        for (int b = 0; b < N_BANDS; ++b) l->sum[b] += block[b];
        l->count += (double)n;
        l->heard_s += (double)n / sr;
        learn_levels(l, usable);
    }
    return l->heard_s;
}

/* too much (+) or too little (-) of each band against the target; 0 where either has nothing.
   Both are set on the average of the bands they share, so only the shape is compared. */
static void learn_deviation(const Learn* l, const float* target, float dev[N_BANDS])
{
    float ml = 0.f, mt = 0.f;
    int n = 0;
    for (int b = 0; b < N_BANDS; ++b)
        if (l->level[b] > LEARN_NONE && target[b] > LEARN_NONE) { ml += l->level[b]; mt += target[b]; ++n; }
    for (int b = 0; b < N_BANDS; ++b)
        dev[b] = (n && l->level[b] > LEARN_NONE && target[b] > LEARN_NONE)
               ? (l->level[b] - ml / (float)n) - (target[b] - mt / (float)n) : 0.f;
}

/* how much louder a curve makes what was heard, dB: the bands' powers, each through its gain */
static float learn_loudness(const Learn* l, const Curve* c)
{
    double in = 0.0, out = 0.0;
    for (int b = 0; b < N_BANDS; ++b) { in += l->sum[b]; out += l->sum[b] * sm_from_db(2.0 * (double)c->gain_db[b]); }
    return in > 0.0 ? (float)sm_db_pow(out / in) : 0.f;
}

static void learn_propose(const Learn* l, const float* target, const Curve* before, Curve* out)
{
    float dev[N_BANDS], raw[N_BANDS], shift;
    learn_deviation(l, target, dev);
    for (int b = 0; b < N_BANDS; ++b) {
        raw[b] = -LEARN_STRENGTH * dev[b];
        if (raw[b] > LEARN_MAX_DB) raw[b] = LEARN_MAX_DB;
        if (raw[b] < -LEARN_MAX_DB) raw[b] = -LEARN_MAX_DB;
    }
    for (int b = 0; b < N_BANDS; ++b) {                    /* eight tenths of itself, a tenth of each neighbour that carried sound */
        float v = 0.8f * raw[b], w = 0.8f;
        if (b > 0 && l->level[b - 1] > LEARN_NONE) { v += 0.1f * raw[b - 1]; w += 0.1f; }
        if (b < N_BANDS - 1 && l->level[b + 1] > LEARN_NONE) { v += 0.1f * raw[b + 1]; w += 0.1f; }
        out->gain_db[b] = l->level[b] > LEARN_NONE ? v / w : 0.f;
        out->q[b] = LEARN_Q;
    }
    /* as loud as the curve it replaces: the whole shape moves, by LEARN_MAX_DB at most, and keeps its shape
       (the shape is within +-LEARN_MAX_DB, the shift too: no gain leaves the equaliser's +-12 dB) */
    shift = learn_loudness(l, before) - learn_loudness(l, out);
    shift = shift > LEARN_MAX_DB ? LEARN_MAX_DB : shift < -LEARN_MAX_DB ? -LEARN_MAX_DB : shift;
    for (int b = 0; b < N_BANDS; ++b) {
        const float g = out->gain_db[b] + (l->level[b] > LEARN_NONE ? shift : 0.f);
        out->gain_db[b] = (float)(int)(g * 10.f + (g < 0.f ? -0.5f : 0.5f)) / 10.f;
    }
}

#endif

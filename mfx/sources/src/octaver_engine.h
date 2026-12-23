/* octaver_engine.h -- Remy's octaver (Acoustic Bass, OCTAVER BUILD12) as the
   OCTAVE slot of MFX (BUILD54). It replaces octave_block.h, which only had
   the Natural voice of an earlier build.

   His run() is kept line for line, cut in two: oe_control() does the
   control-rate part once per block, oe_sample() the audio-rate part for one
   sample, so it slots into MFX's per-sample chain. Everything else is his:

     voice 0 NATURAL  PSOLA-style grains of exactly two periods, one length
                      per tap (the crackle fix of BUILD12)
           1 VINTAGE  OC-2 polarity multiplier, the guitar folded down
           2 SYNTH    tracked oscillator, brightness follows the note
     SPLIT            only what is below it is octaved, the rest passes
     PAD              a held layer, two slots so the last note rings under
                      the next
     VOLUME           dB

   No FFT, no libm, no allocation in the audio path. */
#ifndef OCTAVER_ENGINE_H
#define OCTAVER_ENGINE_H

#include <stdint.h>
#include <string.h>

#define OE_PI       3.14159265358979323846f
#define OE_LN10_20  0.11512925465f
#define OE_BUF      16384u
#define OE_MASK     (OE_BUF - 1u)
#define OE_WIN      1024
#define OE_XF       256
#define OE_RATIO    0.5f
#define OE_MINDELAY 2.0f
#define OE_DECIM    8
#define OE_PBUF     512u
#define OE_PMASK    (OE_PBUF - 1u)
#define OE_PDW      200
#define OE_MINLAG   12
#define OE_MAXLAG   100
#define OE_HOP      64
#define OE_HOLD     90
#define OE_SMOOTH   0.002f
#define OE_FREE     0.050f

typedef struct {
    float  sr;
    float  win[OE_WIN + 1];
    float  xf[OE_XF + 1];
    float *buf;

    /* knobs, as plain values (set before oe_control) */
    int    voice;
    Splice *sp;             /* voice 3, SPLICE (BUILD57): the owner allocates it, NULL = no voice 3 */
    bool   sp_fed;          /* SPLICE was fed during the last block */
    float  k_mix, k_tone, k_split, k_vol_db, k_pad;

    float  mix, mix_t, lp_a, lp_a_t, vol, vol_t;
    float  sp1, sp2, sp3, sp4, sp_a, sp_a_t;
    uint32_t wp;
    float  phase, g1, g2, glen_t, lp_z, inc;
    float  t1, t2; int hi; uint32_t vlock; float flip, mult;
    float  o_dry, o_wet;    /* the last sample, split: what stays guitar, what is the octave (BUILD57) */
    float  osc, env_pk, gate;
    float  pd_pa[2], pd_pb[2], pd_pc[2], pd_inc[2], pd_lvl[2];
    int    pd_act, newnote;
    float  pad, pad_t, pl1, pl2;
    float  dc_x1, dc_y1, env, anti;
    float  pbuf[OE_PBUF];
    float  dec_z1, dec_z2;
    uint32_t dec_cnt, pwp, hop;
    float  sc[OE_MAXLAG + 2];
    float  period, cand;
    uint32_t lost;

    /* control-rate constants of the block */
    float  osc_inc; uint32_t vlock_n;
    float  pd_at, pd_re, pd_lpa, pk_rel, ad, ta, env_at, env_re;
} OctEng;

/* ------------------------- his no-libm helpers ------------------------- */

static float oe_exp_neg(float x)
{
    if (x <= 0.0f)  return 1.0f;
    if (x >= 20.0f) return 0.0f;
    const float y = x * (1.0f / 16.0f);
    float e = 1.0f + y * (-1.0f + y * (0.5f + y * (-1.0f / 6.0f + y * (1.0f / 24.0f))));
    e *= e; e *= e; e *= e; e *= e;
    return e;
}
static float oe_db2lin(float db)
{
    const float k = db * OE_LN10_20;
    return (db >= 0.0f) ? 1.0f / oe_exp_neg(k) : oe_exp_neg(-k);
}
static void oe_tables(float *w, int n, float *x, int m)
{
    double d = 2.0 * (double)OE_PI / (double)n, d2 = d * d;
    double cd = 1.0 - d2 / 2.0 + d2 * d2 / 24.0 - d2 * d2 * d2 / 720.0;
    double sd = d * (1.0 - d2 / 6.0 + d2 * d2 / 120.0);
    double c = 1.0, s = 0.0;
    for (int i = 0; i < n; ++i) {
        w[i] = (float)(0.5 - 0.5 * c);
        const double c2 = c * cd - s * sd; s = s * cd + c * sd; c = c2;
    }
    w[n] = 0.0f;
    d = 0.5 * (double)OE_PI / (double)m; d2 = d * d;
    cd = 1.0 - d2 / 2.0 + d2 * d2 / 24.0 - d2 * d2 * d2 / 720.0;
    sd = d * (1.0 - d2 / 6.0 + d2 * d2 / 120.0);
    c = 1.0; s = 0.0;
    for (int i = 0; i < m; ++i) {
        x[i] = (float)s;
        const double c2 = c * cd - s * sd; s = s * cd + c * sd; c = c2;
    }
    x[m] = 1.0f;
}
static inline float oe_clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float oe_abs(float v) { return v < 0.0f ? -v : v; }
static inline float oe_win_at(const float *w, float p)
{
    const float x = p * (float)OE_WIN; const int i = (int)x;
    return w[i] + (x - (float)i) * (w[i + 1] - w[i]);
}
static inline float oe_sin_at(const float *w, float p)
{
    p -= 0.25f; if (p < 0.0f) p += 1.0f;
    return 1.0f - 2.0f * oe_win_at(w, p);
}
static inline float oe_xf_at(const float *w, float p)
{
    const float x = p * (float)OE_XF; const int i = (int)x;
    return w[i] + (x - (float)i) * (w[i + 1] - w[i]);
}
static inline float oe_read(const float *buf, uint32_t wp, float d)
{
    const uint32_t di = (uint32_t)d; const float f = d - (float)di; const uint32_t b = wp - di;
    const float ym1 = buf[(b + 1u) & OE_MASK], y0 = buf[b & OE_MASK];
    const float y1 = buf[(b - 1u) & OE_MASK], y2 = buf[(b - 2u) & OE_MASK];
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * f + c2) * f + c1) * f + y0;
}

/* ------------------------- his pitch tracker -------------------------- */

static void oe_detect(OctEng *self)
{
    const float *p = self->pbuf, *abuf = self->buf;
    const uint32_t end = self->pwp, awp = self->wp;
    float e1 = 0.0f;
    for (int i = 0; i < OE_PDW; ++i) { const float a = p[(end - OE_PDW + i) & OE_PMASK]; e1 += a * a; }
    if (e1 < 1.0e-6f) { if (++self->lost > OE_HOLD) { self->period = 0.0f; self->cand = 0.0f; } return; }

    float best = 0.0f; int bl = 0;
    for (int lag = OE_MINLAG; lag <= OE_MAXLAG; ++lag) {
        float num = 0.0f, e2 = 0.0f;
        for (int i = 0; i < OE_PDW; ++i) {
            const float a = p[(end - OE_PDW + i) & OE_PMASK];
            const float b = p[(end - OE_PDW + i - lag) & OE_PMASK];
            num += a * b; e2 += b * b;
        }
        const float s = 2.0f * num / (e1 + e2 + 1.0e-9f);
        self->sc[lag] = s;
        if (s > best) { best = s; bl = lag; }
    }
    const float thr = (self->period > 1.0f) ? 0.55f : 0.80f;
    if (best < thr || bl == 0) { if (++self->lost > OE_HOLD) { self->period = 0.0f; self->cand = 0.0f; } return; }
    self->lost = 0;

    int fin = bl;
    for (int lag = OE_MINLAG + 1; lag < OE_MAXLAG; ++lag)
        if (self->sc[lag] >= 0.90f * best && self->sc[lag] > self->sc[lag - 1] && self->sc[lag] >= self->sc[lag + 1]) { fin = lag; break; }

    float frac = 0.0f;
    if (fin > OE_MINLAG && fin < OE_MAXLAG) {
        const float s0 = self->sc[fin - 1], s1 = self->sc[fin], s2 = self->sc[fin + 1];
        const float den = s0 - 2.0f * s1 + s2;
        if (den < -1.0e-9f) frac = oe_clamp(0.5f * (s0 - s2) / den, -0.5f, 0.5f);
    }
    const int pc = (int)(((float)fin + frac) * (float)OE_DECIM + 0.5f);
    int k2 = 960 / pc; if (k2 < 1) k2 = 1;
    const int w2 = k2 * pc;

    float e1f = 0.0f;
    { const uint32_t base = awp - (uint32_t)w2;
      for (int i = 0; i < w2; ++i) { const float a = abuf[(base + (uint32_t)i) & OE_MASK]; e1f += a * a; } }

    float sc2[2 * OE_DECIM + 1], bs = -1.0e30f; int bi = OE_DECIM;
    for (int j = -OE_DECIM; j <= OE_DECIM; ++j) {
        const uint32_t lag = (uint32_t)(pc + j), base = awp - (uint32_t)w2;
        float num = 0.0f, e2f = 0.0f;
        for (int i = 0; i < w2; ++i) {
            const float a = abuf[(base + (uint32_t)i) & OE_MASK];
            const float b = abuf[(base + (uint32_t)i - lag) & OE_MASK];
            num += a * b; e2f += b * b;
        }
        const float sn = 2.0f * num / (e1f + e2f + 1.0e-9f);
        sc2[j + OE_DECIM] = sn;
        if (sn > bs) { bs = sn; bi = j + OE_DECIM; }
    }
    float f2 = 0.0f;
    if (bi > 0 && bi < 2 * OE_DECIM) {
        const float s0 = sc2[bi - 1], s1 = sc2[bi], s2 = sc2[bi + 1];
        const float den = s0 - 2.0f * s1 + s2;
        if (den < -1.0e-12f) f2 = oe_clamp(0.5f * (s0 - s2) / den, -0.5f, 0.5f);
    }
    const float pn = (float)(pc + bi - OE_DECIM) + f2;
    if (self->period <= 1.0f) { self->period = pn; self->cand = pn; self->newnote = 1; }
    else if (oe_abs(pn - self->period) > 3.0f) {
        if (oe_abs(pn - self->cand) < 3.0f) { self->period = pn; self->newnote = 1; }
        self->cand = pn;
    } else { self->period += oe_clamp(pn - self->period, -0.15f, 0.15f); self->cand = pn; }
}

/* ------------------------------ life ---------------------------------- */

static void oe_reset(OctEng *self)
{
    memset(self->buf, 0, OE_BUF * sizeof(float));
    memset(self->pbuf, 0, sizeof self->pbuf);
    self->wp = 0; self->phase = 0.0f; self->lp_z = 0.0f;
    self->g1 = self->g2 = self->glen_t = OE_FREE * self->sr;
    self->inc = (1.0f - OE_RATIO) / self->g1;
    self->sp1 = self->sp2 = self->sp3 = self->sp4 = 0.0f;
    self->t1 = self->t2 = 0.0f; self->hi = 0; self->vlock = 0;
    self->flip = self->mult = 1.0f;
    self->osc = 0.0f; self->env_pk = 0.0f; self->gate = 0.0f;
    for (int i = 0; i < 2; ++i) { self->pd_pa[i] = self->pd_pb[i] = self->pd_pc[i] = self->pd_inc[i] = self->pd_lvl[i] = 0.0f; }
    self->pd_act = 0; self->newnote = 0; self->pl1 = self->pl2 = 0.0f;
    self->dc_x1 = self->dc_y1 = 0.0f; self->env = 0.0f;
    self->dec_z1 = self->dec_z2 = 0.0f; self->dec_cnt = self->pwp = self->hop = 0;
    self->period = 0.0f; self->cand = 0.0f; self->lost = 0;
}

static void oe_init(OctEng *self, float sr, float *buf)
{
    memset(self, 0, sizeof(*self));
    self->sr = sr; self->buf = buf;
    oe_tables(self->win, OE_WIN, self->xf, OE_XF);
    self->sp_a = self->sp_a_t = 0.8f;
    self->mix = self->mix_t = 0.5f;
    self->lp_a = self->lp_a_t = 0.25f;
    self->vol = self->vol_t = 1.0f;
    self->anti = 1.0e-18f;
    self->k_mix = 0.5f; self->k_tone = 2200.0f; self->k_split = 12000.0f;
    oe_reset(self);
}

/* once per block: his control-rate part */
static void oe_control(OctEng *self)
{
    const float sr = self->sr;
    if (self->voice < 0) self->voice = 0;
    if (self->voice > 3) self->voice = 3;
    if (self->voice == 3 && !(self->sp && self->sp->ok)) self->voice = 0;
    /* SPLICE starts clean whenever it was not running the block before
       (the octave just came on, or the voice was just chosen) */
    if (self->voice == 3 && !self->sp_fed) sp_reset(self->sp);
    self->sp_fed = false;
    self->mix_t  = oe_clamp(self->k_mix, 0.0f, 1.0f);
    self->vol_t  = oe_db2lin(oe_clamp(self->k_vol_db, -30.0f, 12.0f));
    self->lp_a_t = oe_clamp(1.0f - oe_exp_neg(2.0f * OE_PI * oe_clamp(self->k_tone, 300.0f, 12000.0f) / sr), 0.0f, 1.0f);
    self->sp_a_t = oe_clamp(1.0f - oe_exp_neg(2.0f * OE_PI * oe_clamp(self->k_split, 100.0f, 12000.0f) / sr), 0.0f, 1.0f);
    self->glen_t = (self->period > 1.0f)
        ? oe_clamp(2.0f * self->period, 64.0f, (float)(OE_BUF - 8u) - OE_MINDELAY)
        : OE_FREE * sr;
    self->osc_inc = (self->period > 1.0f) ? 1.0f / (2.0f * self->period) : 0.0f;
    self->vlock_n = (self->period > 1.0f) ? (uint32_t)(0.6f * self->period) : (uint32_t)(sr / 1500.0f);
    self->pad_t = oe_clamp(self->k_pad, 0.0f, 1.0f);
    if (self->newnote) { self->newnote = 0; self->pd_act ^= 1; }
    if (self->period > 1.0f) self->pd_inc[self->pd_act] = 1.0f / (2.0f * self->period);
    self->pd_at  = 1.0f - oe_exp_neg(1.0f / (0.25f * sr));
    self->pd_re  = 1.0f - oe_exp_neg(1.0f / (2.2f * sr));
    self->pd_lpa = 1.0f - oe_exp_neg(2.0f * OE_PI * 1400.0f / sr);
    self->pk_rel = 1.0f - oe_exp_neg(1.0f / (1.5f * sr));
    self->ad     = 1.0f - oe_exp_neg(2.0f * OE_PI * 2500.0f / sr);
    self->ta     = 1.0f - oe_exp_neg(2.0f * OE_PI * 500.0f / sr);
    self->env_at = 1.0f - oe_exp_neg(1.0f / (0.003f * sr));
    self->env_re = 1.0f - oe_exp_neg(1.0f / (0.150f * sr));
}

/* one sample: his audio-rate loop body */
static inline float oe_sample(OctEng *self, float x)
{
    float *const buf = self->buf;
    const float *const win = self->win;
    self->anti = -self->anti;
    const float anti = self->anti;

    const float dcy = x - self->dc_x1 + 0.9995f * self->dc_y1;
    self->dc_x1 = x; self->dc_y1 = dcy + anti;

    self->sp_a += OE_SMOOTH * (self->sp_a_t - self->sp_a);
    self->sp1 += self->sp_a * (dcy - self->sp1) + anti;
    self->sp2 += self->sp_a * (self->sp1 - self->sp2) + anti;
    self->sp3 += self->sp_a * (self->sp2 - self->sp3) + anti;
    self->sp4 += self->sp_a * (self->sp3 - self->sp4) + anti;
    const float low = self->sp4, high = dcy - low;

    self->wp = (self->wp + 1u) & OE_MASK;
    buf[self->wp] = low;

    const float r = oe_abs(low);
    self->env += (r > self->env ? self->env_at : self->env_re) * (r - self->env);
    self->env += anti;
    if (self->env > self->env_pk) self->env_pk = self->env;
    else self->env_pk += self->pk_rel * (self->env - self->env_pk);

    self->dec_z1 += self->ad * (low - self->dec_z1) + anti;
    self->dec_z2 += self->ad * (self->dec_z1 - self->dec_z2) + anti;
    if (++self->dec_cnt >= OE_DECIM) {
        self->dec_cnt = 0;
        self->pbuf[self->pwp & OE_PMASK] = self->dec_z2;
        ++self->pwp;
        if (++self->hop >= OE_HOP) { self->hop = 0; if (self->env > 0.002f) oe_detect(self); }
    }

    self->mix  += OE_SMOOTH * (self->mix_t  - self->mix);
    self->lp_a += OE_SMOOTH * (self->lp_a_t - self->lp_a);
    self->vol  += OE_SMOOTH * (self->vol_t  - self->vol);

    float wet;
    if (self->voice == 0) {
        float pb = self->phase + 0.5f; if (pb >= 1.0f) pb -= 1.0f;
        wet = oe_win_at(win, self->phase) * oe_read(buf, self->wp, OE_MINDELAY + self->phase * self->g1)
            + oe_win_at(win, pb)          * oe_read(buf, self->wp, OE_MINDELAY + pb * self->g2);
    } else if (self->voice == 3) {
        wet = sp_tick(self->sp, low);       /* chords too: no tracker in the way */
        self->sp_fed = true;
    } else if (self->voice == 1) {
        self->t1 += self->ta * (low - self->t1) + anti;
        self->t2 += self->ta * (self->t1 - self->t2) + anti;
        const float th = 0.06f * self->env + 1.0e-6f;
        if (self->vlock) --self->vlock;
        if (!self->hi && self->t2 > th && !self->vlock) { self->hi = 1; self->flip = -self->flip; self->vlock = self->vlock_n; }
        else if (self->hi && self->t2 < -th) self->hi = 0;
        self->mult += 0.02f * (self->flip - self->mult);
        wet = low * self->mult;
    } else {
        self->osc += self->osc_inc; if (self->osc >= 1.0f) self->osc -= 1.0f;
        const float b = (self->env_pk > 1.0e-5f) ? oe_clamp(self->env / self->env_pk, 0.0f, 1.0f) : 0.0f, b2 = b * b;
        float p2 = self->osc * 2.0f; p2 -= (float)(int)p2;
        float p3 = self->osc * 3.0f; p3 -= (float)(int)p3;
        float p4 = self->osc * 4.0f; p4 -= (float)(int)p4;
        const float body = oe_sin_at(win, self->osc) + 0.45f * b * oe_sin_at(win, p2)
                         + 0.22f * b2 * oe_sin_at(win, p3) + 0.10f * b2 * oe_sin_at(win, p4);
        const float gt = (self->env > 0.0030f && self->osc_inc > 0.0f) ? 1.0f : 0.0f;
        self->gate += 0.0008f * (gt - self->gate);
        wet = 0.85f * body * self->env * self->gate;
    }
    self->lp_z += self->lp_a * (wet - self->lp_z) + anti;

    /* pad: two slots */
    float pd_raw = 0.0f;
    for (int k = 0; k < 2; ++k) {
        const float i0 = self->pd_inc[k];
        self->pd_pa[k] += i0 * 1.0035f; if (self->pd_pa[k] >= 1.0f) self->pd_pa[k] -= 1.0f;
        self->pd_pb[k] += i0 * 0.9965f; if (self->pd_pb[k] >= 1.0f) self->pd_pb[k] -= 1.0f;
        self->pd_pc[k] += i0 * 2.0016f; if (self->pd_pc[k] >= 1.0f) self->pd_pc[k] -= 1.0f;
        const int held = (self->pd_act == k) && (self->env > 0.0030f) && (i0 > 0.0f);
        self->pd_lvl[k] += held ? self->pd_at * (0.16f - self->pd_lvl[k]) : self->pd_re * (0.0f - self->pd_lvl[k]);
        if (self->pad_t > 0.0f || self->pad > 1.0e-6f)
            pd_raw += self->pd_lvl[k] * (oe_sin_at(win, self->pd_pa[k]) + oe_sin_at(win, self->pd_pb[k]) + 0.55f * oe_sin_at(win, self->pd_pc[k]));
    }
    self->pad += OE_SMOOTH * (self->pad_t - self->pad);
    self->pl1 += self->pd_lpa * (pd_raw - self->pl1) + anti;
    self->pl2 += self->pd_lpa * (self->pl1 - self->pl2) + anti;

    const float out = self->vol * (high + oe_xf_at(self->xf, 1.0f - self->mix) * low
                                        + oe_xf_at(self->xf, self->mix) * self->lp_z + self->pad * self->pl2);
    self->o_wet = self->vol * (oe_xf_at(self->xf, self->mix) * self->lp_z + self->pad * self->pl2);
    self->o_dry = out - self->o_wet;

    const float prev = self->phase;
    self->phase += self->inc;
    if (self->phase >= 1.0f) {
        self->phase -= 1.0f;
        if (oe_abs(self->glen_t - self->g1) > 0.5f) { self->g1 = self->glen_t; self->inc = (1.0f - OE_RATIO) / self->g1; }
    } else if (prev < 0.5f && self->phase >= 0.5f) {
        if (oe_abs(self->glen_t - self->g2) > 0.5f) self->g2 = self->glen_t;
    }
    return out;
}

#endif

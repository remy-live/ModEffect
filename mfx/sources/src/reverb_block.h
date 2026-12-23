/* reverb_block.h — MFX's reverb, rebuilt on the principle of Gigaverb, the
 * algorithm Shiroverb is built on. Written from scratch; what is taken from
 * Gigaverb is the idea, not the code:
 *
 *   - every line of the network gets its OWN gain, computed from the decay
 *     time, so the long lines and the short ones die away at the same rate.
 *     With one gain for all (the previous version) the short lines died first
 *     and the tail went metallic;
 *   - a unitary (Householder) mixing matrix, so the network can never gain
 *     energy: with every gain under one it cannot self-oscillate, whatever
 *     the knobs say;
 *   - early reflections tapped off a short pre-delay, then diffusers on the
 *     way in AND on the way out, which is what turns echoes into a wash.
 *
 * The shimmer is kept, because the port exists, but OUT of the loop: the
 * pitched copy is added to the output and never fed back. Fed back, it locked
 * onto the rate of its own grains and hummed — the constant "brrr" Rémy heard
 * with everything up. Its factory setting is zero.
 */
#ifndef REVERB_BLOCK_H
#define REVERB_BLOCK_H

#define RV_LINES   4
#define RV_LEN     8192u
#define RV_MASK    (RV_LEN - 1u)
#define RV_AP      2048u
#define RV_APMASK  (RV_AP - 1u)
#define RV_PRE     4096u
#define RV_PREMASK (RV_PRE - 1u)
#define RV_PS      4096u
#define RV_PSMASK  (RV_PS - 1u)
#define RV_GRAIN   1536.0f
#define RV_NAP     4                     /* two diffusers in, two out */

typedef struct {
    float   *mem;
    float   *line[RV_LINES], *ap[RV_NAP], *pre, *ps;
    uint32_t len[RV_LINES], aplen[RV_NAP], w, apw[RV_NAP], prew, psw;
    float    gain[RV_LINES], gain_t[RV_LINES];
    float    lp[RV_LINES];
    float    tone_z, ps_phase;
    float    damp, damp_t, mix, mix_t, tone_a, tone_a_t, shim, shim_t, ratio, ratio_t;
    float    fs, rt60_c;
} RevBlock;

static int rv_alloc(RevBlock *r, float fs)
{
    memset(r, 0, sizeof(*r));
    r->fs = fs;
    const size_t n = RV_LINES * RV_LEN + RV_NAP * RV_AP + RV_PRE + RV_PS;
    r->mem = (float *)calloc(n, sizeof(float));
    if (!r->mem) return 0;
    float *p = r->mem;
    for (int i = 0; i < RV_LINES; ++i) { r->line[i] = p; p += RV_LEN; }
    for (int i = 0; i < RV_NAP; ++i)   { r->ap[i] = p;   p += RV_AP; }
    r->pre = p; p += RV_PRE;
    r->ps = p;
    /* a large room, lengths mutually prime so no two lines ring together */
    static const float base[RV_LINES] = { 2111.0f, 2687.0f, 3163.0f, 3677.0f };
    static const float apb[RV_NAP]    = { 142.0f, 379.0f, 277.0f, 107.0f };
    const float k = fs / 48000.0f;
    for (int i = 0; i < RV_LINES; ++i) {
        uint32_t l = (uint32_t)(base[i] * k);
        r->len[i] = l > RV_LEN - 4u ? RV_LEN - 4u : l;
    }
    for (int i = 0; i < RV_NAP; ++i) {
        uint32_t l = (uint32_t)(apb[i] * k);
        r->aplen[i] = l > RV_AP - 2u ? RV_AP - 2u : l;
    }
    r->damp = r->damp_t = 0.3f; r->mix = r->mix_t = 0.3f;
    r->tone_a = r->tone_a_t = 0.5f; r->ratio = r->ratio_t = 2.0f;
    r->rt60_c = -1.0f;
    return 1;
}

static void rv_free(RevBlock *r) { free(r->mem); r->mem = NULL; }
static void rv_clear(RevBlock *r)
{
    if (!r->mem) return;
    memset(r->mem, 0, (RV_LINES * RV_LEN + RV_NAP * RV_AP + RV_PRE + RV_PS) * sizeof(float));
    for (int i = 0; i < RV_LINES; ++i) r->lp[i] = 0.0f;
    r->tone_z = 0.0f;
}

/* once per block */
static void rv_set(RevBlock *r, float decay, float damping, float mix,
                   float ratio, float tone, float shimmer)
{
    /* decay 0..1 -> RT60 from 0.4 s to 14 s, on an exponential law */
    const float rt60 = 0.4f * f_exp(3.55f * clampf(decay, 0.0f, 1.0f));
    if (rt60 != r->rt60_c) {
        r->rt60_c = rt60;
        for (int i = 0; i < RV_LINES; ++i)
            /* each line loses 60 dB in rt60 seconds: 10^(-3 len / (rt60 fs)) */
            r->gain_t[i] = f_exp(-6.90775528f * (float)r->len[i] / (rt60 * r->fs));
    }
    r->damp_t   = 0.05f + 0.80f * clampf(damping, 0.0f, 1.0f);
    r->mix_t    = clampf(mix, 0.0f, 1.0f);
    r->ratio_t  = clampf(ratio, 0.5f, 2.0f);
    const float f = 1500.0f * f_exp(2.08f * clampf(tone, 0.0f, 1.0f));   /* 1.5 to 12 kHz */
    r->tone_a_t = clampf(1.0f - f_exp(-6.28318531f * f / r->fs), 0.0f, 1.0f);
    r->shim_t   = 0.5f * clampf(shimmer, 0.0f, 1.0f);
}

static inline float rv_allpass(RevBlock *r, int a, float in, float g)
{
    const uint32_t rd = (r->apw[a] - r->aplen[a]) & RV_APMASK;
    const float d = r->ap[a][rd];
    const float y = d - g * in;
    r->ap[a][r->apw[a] & RV_APMASK] = in + g * y;
    r->apw[a] = (r->apw[a] + 1u) & RV_APMASK;
    return y;
}

static inline float rv_run(RevBlock *r, float x)
{
    if (!r->mem) return x;
    const float k = 0.0015f;
    for (int i = 0; i < RV_LINES; ++i) r->gain[i] += k * (r->gain_t[i] - r->gain[i]);
    r->damp += k * (r->damp_t - r->damp);     r->mix += k * (r->mix_t - r->mix);
    r->tone_a += k * (r->tone_a_t - r->tone_a); r->shim += k * (r->shim_t - r->shim);
    r->ratio += k * (r->ratio_t - r->ratio);

    /* pre-delay with early reflections tapped off it */
    r->pre[r->prew & RV_PREMASK] = x;
    const uint32_t pw = r->prew;
    const float early = 0.50f * r->pre[(pw -  457u) & RV_PREMASK]
                      + 0.38f * r->pre[(pw -  911u) & RV_PREMASK]
                      + 0.27f * r->pre[(pw - 1453u) & RV_PREMASK]
                      + 0.18f * r->pre[(pw - 2089u) & RV_PREMASK];
    const float into = r->pre[(pw - 384u) & RV_PREMASK];      /* 8 ms before the room */
    r->prew = (r->prew + 1u) & RV_PREMASK;

    /* input diffusion */
    float in = rv_allpass(r, 0, 0.30f * into, 0.70f);
    in = rv_allpass(r, 1, in, 0.60f);

    /* the network */
    float o[RV_LINES];
    for (int i = 0; i < RV_LINES; ++i) {
        const float d = r->line[i][(r->w - r->len[i]) & RV_MASK];
        r->lp[i] += (1.0f - r->damp) * (d - r->lp[i]);
        o[i] = r->lp[i] * r->gain[i];
    }
    /* Householder: y = x - (2/N) sum(x), orthogonal, so energy never grows */
    const float s = 0.5f * (o[0] + o[1] + o[2] + o[3]);
    for (int i = 0; i < RV_LINES; ++i)
        r->line[i][r->w & RV_MASK] = in + (o[i] - s);
    r->w = (r->w + 1u) & RV_MASK;

    /* output diffusion smooths the tail into a wash */
    float tail = 0.5f * (o[0] - o[1] + o[2] - o[3]);
    tail = rv_allpass(r, 2, tail, 0.50f);
    tail = rv_allpass(r, 3, tail, 0.50f);

    /* shimmer: a pitched copy ADDED to the output, never fed back */
    float sh = 0.0f;
    if (r->shim > 0.0005f) {
        r->ps[r->psw & RV_PSMASK] = tail;
        r->ps_phase += (r->ratio - 1.0f) / RV_GRAIN;
        if (r->ps_phase >= 1.0f) r->ps_phase -= 1.0f;
        if (r->ps_phase < 0.0f)  r->ps_phase += 1.0f;
        for (int t = 0; t < 2; ++t) {
            float ph = r->ps_phase + 0.5f * (float)t;
            if (ph >= 1.0f) ph -= 1.0f;
            const float dly = (1.0f - ph) * RV_GRAIN + 2.0f;
            const float pos = (float)r->psw - dly;
            const int32_t i0 = (int32_t)(pos < 0 ? pos - 1.0f : pos);
            const float fr = pos - (float)i0;
            const float a = r->ps[(uint32_t)i0 & RV_PSMASK];
            const float b = r->ps[(uint32_t)(i0 + 1) & RV_PSMASK];
            sh += f_sin_turn(0.5f * ph) * (a + fr * (b - a));
        }
        r->psw = (r->psw + 1u) & RV_PSMASK;
    }

    const float wet = 0.35f * early + tail + r->shim * 0.7f * sh;
    r->tone_z += r->tone_a * (wet - r->tone_z);
    return x * (1.0f - r->mix) + r->tone_z * r->mix * 1.2f;
}

/* The wet signal alone. MFX mixes it itself, so that switching the reverb
   off can stop FEEDING it while what already rings is left to die away. */
static inline float rv_wet(RevBlock *r, float x)
{
    const float keep = r->mix_t, keepc = r->mix;
    r->mix_t = 1.0f; r->mix = 1.0f;
    const float y = rv_run(r, x) / 1.2f;
    r->mix_t = keep; r->mix = keepc;
    return y;
}

#endif

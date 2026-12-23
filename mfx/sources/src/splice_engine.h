/* MFX -- SPLICE, the fourth voice of the OCTAVE slot (BUILD57).

   A C port, mono, of MOD Audio's Splice Shifter "Fix2" engine
   (github.com/mod-audio/mod-splice-shifter, SpliceShifterFix2/src/SpliceEngine.cpp),
   itself a port of TONE3000's PitchShift (github.com/tone-3000/tone3000-plugin,
   plugin/src/PitchShift.cpp, commit 1bbb21b). Every tuning constant is theirs.

   What changed in this port: C99, one channel, no libm (MFX links libc
   only), the Tonality crossover and the Mix stage are left out (the OCTAVE
   slot has its own Tone, Split and Mix), the window is fixed at 30 ms (their
   default), and the engine returns only the shifted signal, faded in from
   silence once its ring is primed.

   How it works (theirs): a read tap drifts through a ring at the pitch
   ratio; near the end of the buffer it jumps to where the recent waveform
   matches best (normalised cross-correlation) with a crossfade; a pick attack
   re-syncs the tap to the front of the buffer. No pitch tracking: chords
   shift too.

   MIT License
   Copyright (c) 2026 TONE3000 (the pitch-shift engine)
   Copyright (c) 2026 MOD Audio Limited (the LV2 port, MOD changes)
   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to deal
   in the Software without restriction, including without limitation the rights
   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
   copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:
   The above copyright notice and this permission notice shall be included in all
   copies or substantial portions of the Software.
   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
   SOFTWARE.

   Needs, from the including file: f_exp(float), f_cos_turn(float). */
#ifndef SPLICE_ENGINE_H
#define SPLICE_ENGINE_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#define SP_FADE_MS        30.0
#define SP_FADE_MAX_MS    120.0
#define SP_FADE_MIN_MS    6.0
#define SP_FADE_NCC_HI    0.95
#define SP_FADE_NCC_LO    0.6
#define SP_ONSET_FADE_MS  2.0
#define SP_MAX_CORR_MS    25.0
#define SP_ONSET_SPAN_MS  4.0
#define SP_REFRACT_MS     40.0
#define SP_DET_HPF_HZ     600.0
#define SP_DET_SMOOTH_MS  2.0
#define SP_HIST           50
#define SP_HIST_SKIP      5
#define SP_ONSET_OVER_MIN 7.94
#define SP_ONSET_OVER_MAX 3.98
#define SP_COARSE_RATE    12000.0
#define SP_LEAD_MS        4.0
#define SP_UP_LAND_SHARE  0.5
#define SP_KEEP_SAMPLES   20.0
#define SP_LEAD_LONG_MS   16.0
#define SP_BLEND_S        0.025
#define SP_WINDOW_MS      30
#define SP_WINDOW_MAX_MS  60
#define SP_MIN_DELAY_MS   2.0
#define SP_TOP            3
#define SP_MAX_REFINE     (3 * 31)

static inline double sp_sqrt(double x) { return __builtin_sqrt(x); }
static inline double sp_absd(double x) { return x < 0.0 ? -x : x; }
static inline int64_t sp_floor(double x) { int64_t i = (int64_t)x; return (x < 0.0 && (double)i != x) ? i - 1 : i; }
static inline int64_t sp_ceil(double x)  { int64_t i = (int64_t)x; return (x > 0.0 && (double)i != x) ? i + 1 : i; }
static inline int sp_imin(int a, int b) { return a < b ? a : b; }
static inline int sp_imax(int a, int b) { return a > b ? a : b; }
static inline double sp_clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

typedef struct { float *buf; uint32_t mask; } SpRing;
typedef struct { float *buf; uint32_t mask; int size; } SpMRing;

typedef struct {
    bool active, ready;
    int lo, hi, next, per_sample, lead;
    int refine_d[SP_MAX_REFINE];
    int n_refine, next_refine, n_top;
    bool refining;
    int credit;
    double best_score, best_ncc;
    int best_delay;
    int64_t now0, a0, result_jump;
    double top_score[SP_TOP];
    int top_delay[SP_TOP];
} SpSearch;

typedef struct {
    double sr, ratio;
    float  semitones;
    bool   ok;                         /* the memory is there */

    /* power: fades in once primed */
    float  pf, pf_step; int prime_left;

    SpRing ring;                       /* the audio */
    SpMRing control, control_dec;      /* the control signal, full and quarter rate */
    float  dec_acc;
    float *ref_dec; double ref_dec_xx; int corr_len_dec;
    float *ref; double ref_xx;
    int64_t written;

    int d_min, d_max, corr_len;
    int fade_len, fade_max_len, fade_min_len, fade_lo, fade_hi, onset_fade_len;
    int onset_span, refractory, cell_len, coarse, search_lead, search_lead_now, search_lead_long;

    double r_a, r_b;
    bool fading;
    double fade, fade_inc, fade_ncc;

    SpSearch search;

    double hp_a, hp_z1, hp_z2, smooth_a, e_hf;
    float  min_hist[SP_HIST], max_hist[SP_HIST];
    double min_acc, max_acc;
    int64_t last_onset, cached_cell;
    double cached_min, cached_max;
} Splice;

static int sp_pow2(int n) { int s = 1; while (s < n) s <<= 1; return s; }

static inline float sp_at(const SpRing *r, int64_t i) { return r->buf[(uint32_t)i & r->mask]; }
static inline float sp_read(const SpRing *r, double pos)
{
    const int64_t i = sp_floor(pos);
    const float t = (float)(pos - (double)i);
    const float xm1 = sp_at(r, i - 1), x0 = sp_at(r, i), x1 = sp_at(r, i + 1), x2 = sp_at(r, i + 2);
    const float c = 0.5f * (x1 - xm1), v = x0 - x1, w = c + v;
    const float a = w + v + 0.5f * (x2 - x0), b = w + a;
    return ((a * t - b) * t + c) * t + x0;
}
static inline void sp_mwrite(SpMRing *r, int64_t i, float x)
{
    const uint32_t k = (uint32_t)i & r->mask;
    r->buf[k] = x; r->buf[k + (uint32_t)r->size] = x;
}
static inline const float *sp_window(const SpMRing *r, int64_t i, int n)
{
    const uint32_t k = (uint32_t)i & r->mask;
    return r->buf + ((int)k + r->size - n);
}

static void sp_update_fade_range(Splice *s)
{
    const double drift = sp_absd(1.0 - s->ratio);
    double hi = s->fade_max_len, lead = s->search_lead;
    int floor_ = s->fade_min_len;
    if (s->ratio > 1.0) {
        double h2 = (double)(s->d_max - s->d_min) / (6.0 * drift);
        hi = hi < h2 ? hi : h2;
        if (hi < s->fade_min_len) hi = s->fade_min_len;
        const double cost = drift * (2.0 * hi + lead + 4.0) + 6.0;
        const double budget = s->d_max * (1.0 - SP_UP_LAND_SHARE);
        if (cost > budget) { const double sc = budget / cost; hi *= sc; lead *= sc; floor_ = 8; }
    }
    s->fade_hi = sp_imax(floor_, (int)hi);
    s->fade_lo = sp_imin(s->fade_len, s->fade_hi);
    s->search_lead_now = sp_imax(1, (int)lead);
}

static int sp_low_guard(const Splice *s)
{
    const double up = s->ratio - 1.0 > 0.0 ? s->ratio - 1.0 : 0.0;
    return sp_imax(s->d_min, (int)(up * s->fade_hi) + 4);
}

static int sp_fade_for(const Splice *s, double ncc, double room)
{
    const double t = sp_clampd((SP_FADE_NCC_HI - ncc) / (SP_FADE_NCC_HI - SP_FADE_NCC_LO), 0.0, 1.0);
    double len = s->fade_lo + t * (s->fade_hi - s->fade_lo);
    if (room < len) len = room;
    return sp_imax(8, (int)len);
}

static void sp_search_clear(SpSearch *q)
{
    memset(q, 0, sizeof *q);
    q->per_sample = 1; q->n_top = 3;
    q->best_score = -1e9;
    for (int k = 0; k < SP_TOP; ++k) q->top_score[k] = -1e9;
}

static void sp_reset(Splice *s)
{
    if (!s->ok) return;
    memset(s->ring.buf, 0, sizeof(float) * (s->ring.mask + 1u));
    memset(s->control.buf, 0, sizeof(float) * 2u * (uint32_t)s->control.size);
    memset(s->control_dec.buf, 0, sizeof(float) * 2u * (uint32_t)s->control_dec.size);
    s->dec_acc = 0.0f;
    s->r_a = s->r_b = (double)(s->written - s->d_min);
    s->prime_left = s->d_min + 8;
    s->pf = 0.0f;
    s->fading = false;
    sp_search_clear(&s->search);
    s->hp_z1 = s->hp_z2 = 0.0; s->e_hf = 0.0;
    for (int i = 0; i < SP_HIST; ++i) { s->min_hist[i] = 1e9f; s->max_hist[i] = 0.0f; }
    s->min_acc = 1e9; s->max_acc = 0.0;
    s->last_onset = -(1 << 30);
    s->cached_cell = -1;
}

static double sp_ncc(const Splice *s, int64_t b)
{
    const float *y = sp_window(&s->control, b, s->corr_len), *x = s->ref;
    float xy[8] = {0}, yy[8] = {0};
    int i = 0;
    for (; i + 8 <= s->corr_len; i += 8)
        for (int k = 0; k < 8; ++k) { xy[k] += x[i + k] * y[i + k]; yy[k] += y[i + k] * y[i + k]; }
    for (; i < s->corr_len; ++i) { xy[0] += x[i] * y[i]; yy[0] += y[i] * y[i]; }
    double sxy = 0.0, syy = 0.0;
    for (int k = 0; k < 8; ++k) { sxy += xy[k]; syy += yy[k]; }
    return sxy / (sp_sqrt(s->ref_xx * syy) + 1e-9);
}

static double sp_ncc_dec(const Splice *s, int64_t b)
{
    const float *y = sp_window(&s->control_dec, b / s->coarse, s->corr_len_dec), *x = s->ref_dec;
    float xy[8] = {0}, yy[8] = {0};
    int i = 0;
    for (; i + 8 <= s->corr_len_dec; i += 8)
        for (int k = 0; k < 8; ++k) { xy[k] += x[i + k] * y[i + k]; yy[k] += y[i + k] * y[i + k]; }
    for (; i < s->corr_len_dec; ++i) { xy[0] += x[i] * y[i]; yy[0] += y[i] * y[i]; }
    double sxy = 0.0, syy = 0.0;
    for (int k = 0; k < 8; ++k) { sxy += xy[k]; syy += yy[k]; }
    return sxy / (sp_sqrt(s->ref_dec_xx * syy) + 1e-9);
}

static void sp_begin_search(Splice *s, int lo, int hi, int lead)
{
    SpSearch *q = &s->search;
    q->active = true; q->ready = false;
    q->now0 = s->written - 1;
    q->a0 = sp_floor(s->r_a);
    q->lo = lo; q->hi = hi > lo ? hi : lo;
    q->next = q->hi;
    if (s->coarse > 1) {
        const int64_t m = ((q->now0 - q->hi) % s->coarse + s->coarse) % s->coarse;
        q->next = q->hi - (int)m;
    }
    q->best_score = -1e9; q->best_delay = lo;
    for (int k = 0; k < SP_TOP; ++k) { q->top_score[k] = -1e9; q->top_delay[k] = lo; }
    const float *x = sp_window(&s->control, q->a0, s->corr_len);
    memcpy(s->ref, x, sizeof(float) * (size_t)s->corr_len);
    s->ref_xx = 0.0;
    for (int i = 0; i < s->corr_len; ++i) s->ref_xx += (double)x[i] * x[i];
    if (s->coarse > 1) {
        const int off = s->corr_len - s->corr_len_dec * s->coarse;
        const float inv = 1.0f / (float)s->coarse;
        s->ref_dec_xx = 0.0;
        for (int j = 0; j < s->corr_len_dec; ++j) {
            float acc = 0.0f;
            for (int k = 0; k < s->coarse; ++k) acc += x[off + j * s->coarse + k];
            s->ref_dec[j] = acc * inv;
            s->ref_dec_xx += (double)s->ref_dec[j] * s->ref_dec[j];
        }
    }
    q->lead = lead;
    q->n_top = lead > 0 ? SP_TOP : 1;
    q->refining = false;
    q->n_refine = q->next_refine = 0;
    q->credit = 0;
    const int candidates = (q->hi - q->lo) / s->coarse + 1;
    const int refine_units = s->coarse > 1 ? q->n_top * (2 * s->coarse - 1) * s->coarse : 0;
    const int units = candidates + refine_units;
    q->per_sample = lead > 0 ? (units + lead - 1) / lead : units;
}

static void sp_consider(Splice *s, int d, bool coarse)
{
    SpSearch *q = &s->search;
    const double cur = (double)(q->now0 - q->a0);
    double jump = sp_absd(cur - (double)d); if (jump < 1.0) jump = 1.0;
    const double ncc = coarse ? sp_ncc_dec(s, q->now0 - d) : sp_ncc(s, q->now0 - d);
    const double sc = -(1.0 - ncc) / jump;
    if (coarse) {
        for (int k = 0; k < SP_TOP; ++k)
            if (sc > q->top_score[k]) {
                for (int m = SP_TOP - 1; m > k; --m) { q->top_score[m] = q->top_score[m - 1]; q->top_delay[m] = q->top_delay[m - 1]; }
                q->top_score[k] = sc; q->top_delay[k] = d;
                break;
            }
    }
    if (sc > q->best_score) { q->best_score = sc; q->best_delay = d; q->best_ncc = ncc; }
}

static inline bool sp_available(const Splice *s, int d) { return s->search.now0 - d <= s->written; }

static void sp_step_search(Splice *s, int units)
{
    SpSearch *q = &s->search;
    q->credit = sp_imin(q->credit + units, 4 * q->per_sample);
    while (!q->refining && q->credit > 0 && q->next >= q->lo) {
        if (!sp_available(s, q->next)) return;
        sp_consider(s, q->next, s->coarse > 1);
        q->next -= s->coarse;
        --q->credit;
    }
    if (!q->refining && q->next < q->lo) {
        q->refining = true;
        q->n_refine = q->next_refine = 0;
        if (s->coarse > 1) {
            for (int k = 0; k < q->n_top; ++k) {
                if (q->top_score[k] < -1e8) continue;
                const int c = q->top_delay[k];
                bool dup = false;
                for (int m = 0; m < k; ++m) dup = dup || q->top_delay[m] == c;
                if (dup) continue;
                const int d0 = sp_imax(q->lo, c - s->coarse + 1), d1 = sp_imin(q->hi, c + s->coarse - 1);
                for (int d = d0; d <= d1; ++d) {
                    bool seen = false;
                    for (int m = 0; m < q->n_refine; ++m) seen = seen || q->refine_d[m] == d;
                    if (!seen && q->n_refine < SP_MAX_REFINE) q->refine_d[q->n_refine++] = d;
                }
            }
            q->best_score = -1e9;
        }
    }
    if (q->refining) {
        while (q->credit > 0 && q->next_refine < q->n_refine) {
            if (!sp_available(s, q->refine_d[q->next_refine])) return;
            sp_consider(s, q->refine_d[q->next_refine++], false);
            q->credit -= s->coarse;
        }
        if (q->next_refine >= q->n_refine) {
            q->result_jump = (q->now0 - q->best_delay) - q->a0;
            q->active = false; q->ready = true; q->credit = 0;
        }
    }
}

static void sp_start_fade(Splice *s, int64_t jump, int fade_samples)
{
    s->search.ready = false;
    const double dest = (double)(s->written - 1) - (s->r_a + (double)jump);
    if (dest < 2.0 || dest > (double)(s->ring.mask + 1u) - 8.0) return;
    s->r_b = s->r_a + (double)jump;
    s->fading = true;
    s->fade = 0.0;
    s->fade_inc = 1.0 / fade_samples;
    s->fade_ncc = sp_clampd(s->search.best_ncc, 0.0, 1.0);
}

static bool sp_detect_onset(Splice *s, double x)
{
    const int64_t now = s->written - 1;
    const double hp = x - s->hp_z1 + s->hp_a * s->hp_z2;
    s->hp_z1 = x; s->hp_z2 = hp;
    s->e_hf = s->smooth_a * s->e_hf + (1.0 - s->smooth_a) * hp * hp;
    const int64_t cell = now / s->cell_len;
    if (now % s->cell_len == 0 && now > 0) {
        const int prev = (int)((cell - 1) % SP_HIST);
        s->min_hist[prev] = (float)s->min_acc;
        s->max_hist[prev] = (float)s->max_acc;
        s->min_acc = 1e9; s->max_acc = 0.0;
    }
    if (s->e_hf < s->min_acc) s->min_acc = s->e_hf;
    if (s->e_hf > s->max_acc) s->max_acc = s->e_hf;
    if (cell != s->cached_cell) {
        s->cached_cell = cell;
        s->cached_min = 1e9; s->cached_max = 0.0;
        for (int back = SP_HIST_SKIP; back < SP_HIST; ++back) {
            const int c = (int)((cell - back + 4 * SP_HIST) % SP_HIST);
            if (s->min_hist[c] < s->cached_min) s->cached_min = s->min_hist[c];
            if (s->max_hist[c] > s->cached_max) s->cached_max = s->max_hist[c];
        }
    }
    return s->e_hf > 1e-7 && s->e_hf > s->cached_min * SP_ONSET_OVER_MIN && s->e_hf > s->cached_max * SP_ONSET_OVER_MAX;
}

/* not real time: allocates */
static void sp_init(Splice *s, double sr)
{
    memset(s, 0, sizeof *s);
    s->sr = sr;
    s->fade_len     = sp_imax(8, (int)(sr * SP_FADE_MS * 0.001));
    s->fade_max_len = sp_imax(s->fade_len, (int)(sr * SP_FADE_MAX_MS * 0.001));
    s->fade_min_len = sp_imax(8, (int)(sr * SP_FADE_MIN_MS * 0.001));
    s->onset_fade_len = sp_imax(8, (int)(sr * SP_ONSET_FADE_MS * 0.001));
    s->onset_span   = (int)(sr * SP_ONSET_SPAN_MS * 0.001);
    s->refractory   = (int)(sr * SP_REFRACT_MS * 0.001);
    s->search_lead  = sp_imax(1, (int)(sr * SP_LEAD_MS * 0.001));
    s->search_lead_long = sp_imax(s->search_lead, (int)(sr * SP_LEAD_LONG_MS * 0.001));
    s->cell_len     = sp_imax(1, (int)(sr * 0.001));
    s->coarse       = (int)(sr / SP_COARSE_RATE + 0.5); if (s->coarse < 1) s->coarse = 1; if (s->coarse > 16) s->coarse = 16;
    s->hp_a         = (double)f_exp((float)(-2.0 * 3.14159265358979 * SP_DET_HPF_HZ / sr));
    s->smooth_a     = (double)f_exp((float)(-1.0 / (sr * SP_DET_SMOOTH_MS * 0.001)));
    const int max_corr = (int)(sr * SP_MAX_CORR_MS * 0.001);
    const int reach = (int)(sr * SP_WINDOW_MAX_MS * 0.001) + max_corr + s->fade_max_len + 2 * s->search_lead
                    + 3 * (s->search_lead_long + 4) + 64;
    const int rs = sp_pow2(reach);
    s->ring.buf = (float *)calloc((size_t)rs, sizeof(float)); s->ring.mask = (uint32_t)(rs - 1);
    s->control.size = rs; s->control.mask = (uint32_t)(rs - 1);
    s->control.buf = (float *)calloc((size_t)rs * 2, sizeof(float));
    const int ds = sp_pow2(reach / s->coarse + 8);
    s->control_dec.size = ds; s->control_dec.mask = (uint32_t)(ds - 1);
    s->control_dec.buf = (float *)calloc((size_t)ds * 2, sizeof(float));
    s->ref = (float *)calloc((size_t)max_corr + 1, sizeof(float));
    s->ref_dec = (float *)calloc((size_t)(max_corr / s->coarse + 2), sizeof(float));
    s->ok = s->ring.buf && s->control.buf && s->control_dec.buf && s->ref && s->ref_dec;
    s->d_min = (int)(sr * SP_MIN_DELAY_MS * 0.001);
    s->d_max = (int)(sr * SP_WINDOW_MS * 0.001);
    s->corr_len = sp_imin(s->d_max, max_corr);
    s->corr_len_dec = s->corr_len / s->coarse;
    s->ratio = 0.5; s->semitones = -12.0f;
    s->pf_step = (float)(1.0 / (SP_BLEND_S * sr));
    sp_update_fade_range(s);
    sp_reset(s);
}

static void sp_free(Splice *s)
{
    free(s->ring.buf); free(s->control.buf); free(s->control_dec.buf); free(s->ref); free(s->ref_dec);
    memset(s, 0, sizeof *s);
}

/* once per block: the shift, in semitones (-24..+24) */
static void sp_set_semitones(Splice *s, float st)
{
    if (st == s->semitones) return;
    s->semitones = st;
    const double ratio = (double)f_exp(st * 0.0577622650f);          /* 2^(st/12) */
    const int dn = ratio > 1.0 ? 1 : ratio < 1.0 ? -1 : 0, dp = s->ratio > 1.0 ? 1 : s->ratio < 1.0 ? -1 : 0;
    if (dn != dp || sp_absd(ratio - s->ratio) > 0.1 || sp_absd(ratio - s->ratio) * (s->search.lead + 4) > SP_KEEP_SAMPLES)
        sp_search_clear(&s->search);
    s->ratio = ratio;
    sp_update_fade_range(s);
}

/* one sample in, the shifted sample out (silence until primed, then faded in) */
static inline float sp_tick(Splice *s, float x)
{
    if (!s->ok) return 0.0f;
    const double ratio = s->ratio, drift = sp_absd(1.0 - ratio);
    const double lead_drift = drift * (s->search_lead_now + 4);
    const int lead_drift_i = (int)sp_ceil(lead_drift);
    const int fade_drift = (int)sp_ceil(drift * (ratio > 1.0 ? s->fade_hi : s->fade_min_len));

    const int64_t now = s->written++;
    s->ring.buf[(uint32_t)now & s->ring.mask] = x;
    sp_mwrite(&s->control, now, x);
    if (s->coarse > 1) {
        s->dec_acc += x;
        if ((now + 1) % s->coarse == 0) { sp_mwrite(&s->control_dec, (now + 1) / s->coarse - 1, s->dec_acc / (float)s->coarse); s->dec_acc = 0.0f; }
    }

    const double delay = (double)now - s->r_a;
    const int guard = sp_low_guard(s);
    const bool onset = sp_detect_onset(s, x);
    const int land_lo = ratio > 1.0 ? sp_imin(guard + fade_drift + lead_drift_i + 2, s->d_max) : s->d_min;
    const int land_hi = ratio < 1.0 ? sp_imax(s->d_min, s->d_max - fade_drift - lead_drift_i - 2) : s->d_max;
    if (!s->fading) {
        if (onset && now - s->last_onset > s->refractory && delay > land_lo + s->onset_span) {
            s->last_onset = now;
            sp_begin_search(s, land_lo, sp_imin(land_lo + s->onset_span, s->d_max), 0);
            sp_step_search(s, s->search.per_sample);
            sp_start_fade(s, s->search.result_jump, s->onset_fade_len);
            for (int i = 0; i < SP_HIST; ++i) s->min_hist[i] = s->max_hist[i] = (float)s->e_hf;
            s->min_acc = s->max_acc = s->e_hf;
            s->cached_cell = -1;
        } else if (ratio < 1.0) {
            if (!s->search.active && !s->search.ready && delay >= s->d_max - drift * (s->search_lead_long + 4)) {
                const int left = (int)sp_floor((s->d_max - delay) / drift) - 4;
                const int lead = sp_imax(s->search_lead_now, sp_imin(s->search_lead_long, left));
                const int shift = (int)sp_ceil(drift * (lead + 4));
                const int lo = land_lo - shift;
                sp_begin_search(s, lo, sp_imax(lo, land_hi - shift), lead);
            }
            if (s->search.ready && delay >= s->d_max) {
                const double dest = delay - (double)s->search.result_jump;
                const double room = ((double)s->d_max - dest - lead_drift - 2.0) / drift;
                sp_start_fade(s, s->search.result_jump, sp_fade_for(s, s->search.best_ncc, room));
            }
        } else if (ratio > 1.0) {
            if (!s->search.active && !s->search.ready && delay <= guard + drift * (s->search_lead_long + 4)) {
                const int left = (int)sp_floor((delay - guard) / drift) - 4;
                const int lead = sp_imax(s->search_lead_now, sp_imin(s->search_lead_long, left));
                const int shift = (int)sp_ceil(drift * (lead + 4));
                sp_begin_search(s, land_lo + shift, land_hi + shift, lead);
            }
            if (s->search.ready && delay <= guard) sp_start_fade(s, s->search.result_jump, sp_fade_for(s, s->search.best_ncc, s->fade_hi));
        }
    }
    if (s->search.active) sp_step_search(s, s->search.per_sample);

    float ga = 1.0f, gb = 0.0f;
    if (s->fading) {
        gb = 0.5f - 0.5f * f_cos_turn((float)(0.5 * s->fade));
        ga = 1.0f - gb;
        const float r = (float)s->fade_ncc;
        const float norm = (float)sp_sqrt((double)(ga * ga + gb * gb + 2.0f * ga * gb * r));
        ga /= norm; gb /= norm;
        s->fade += s->fade_inc;
    }
    if (s->prime_left > 0) --s->prime_left;
    else if (s->pf < 1.0f) { s->pf += s->pf_step; if (s->pf > 1.0f) s->pf = 1.0f; }
    float wet = sp_read(&s->ring, s->r_a);
    if (s->fading) wet = wet * ga + gb * sp_read(&s->ring, s->r_b);
    if (s->fading && s->fade >= 1.0) { s->r_a = s->r_b; s->fading = false; }
    s->r_a += ratio; s->r_b += ratio;
    return s->pf * wet;
}

#endif

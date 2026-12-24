/* Anti-Larsen — a feedback catcher for the MOD Dwarf, made for a sub-page: no footswitch.
 *
 * Two independent lanes (in N -> out N), to put at the very end of the chain. Each one listens to what it
 * sends out, and when a howl starts it places a narrow cut on it, by itself; if the howl goes on, the cut
 * deepens, and once as deep as DEPTH allows it widens (twice at most). Six cuts a lane. Nothing is touched while nothing howls: with no cut in place the samples go
 * through as they came.
 *
 * What it takes for a howl. Every 1024 samples the last 2048 are analysed (Hann window, FFT), and the
 * strongest line between 60 Hz and 10 kHz is a howl if ALL of this holds, for long enough:
 *   - it is loud enough, and stands far above the rest of the spectrum;
 *   - it has no harmonics and is nobody's harmonic: a note sung or played carries 2f and 3f, a howl is a
 *     bare sine (a clipping amplifier gives it a third harmonic: 3f is judged 12 dB less strictly);
 *   - it stays on the same frequency, and it does not fade: a plucked note dies away, a howl grows or
 *     holds.
 * SENS sets how long "long enough" is and how strict each test is. A bare, steady, sustained sine that is
 * NOT a howl — a whistle, a flute, a synth pad on one note — passes the same tests and gets cut too: that
 * is the price of the method, and the reason for SENS OFF (keep the cuts, catch nothing new).
 *
 * The three encoders only turn:  1 chooses the setting (SENS, DEPTH, HOLD),  2 sets it,  3 is CLEAR.
 * Libc only: the mathematics are in sub-math.h.
 */
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <lv2/core/lv2.h>
#include "sub-math.h"
#include "sub-page.h"

#ifndef BUILD_TAG
#define BUILD_TAG "ANTILARSEN_BUILD0_NATIVE"
#endif
__attribute__((used)) static const volatile char build_tag[] = "BUILD_TAG=" BUILD_TAG;

#define PLUGIN_URI "http://moddevices.com/plugins/remy/antilarsen"

/* The ports. Only ever added at the end; never renamed, never removed. */
enum {
    P_IN1 = 0, P_OUT1,              /*  0, 1 */
    P_IN2, P_OUT2,                  /*  2, 3 */
    P_ENC1, P_ENC2, P_ENC3,         /*  4..6  the three encoders of the sub-page (read by detents) */
    P_SENS,                         /*  7     0 OFF (keep the cuts, catch nothing new), 1 careful .. 5 quick */
    P_DEPTH,                        /*  8     how deep a cut may go, dB */
    P_HOLD,                         /*  9     0 LOCK (a cut stays until CLEAR), 1..4: let go after 5, 10, 20, 40 s */
    P_CLEAR,                        /* 10     momentary: remove every cut */
    P_COUNT,                        /* 11     out: cuts in place, both lanes */
    P_LAST,                         /* 12     out: the frequency of the latest cut, Hz */
    N_PORTS
};

#define N_CH        2
#define N_NOTCH     6
#define FFT_N       2048
#define FFT_HALF    (FFT_N / 2)
#define HOP         (FFT_N / 2)
#define F_LOW       60.0          /* what is searched */
#define F_HIGH      10000.0
#define FIRST_DB    6.0f          /* a new cut */
#define STEP_DB     3.0f          /* each time the howl is caught again */
#define Q_MAX       30.0          /* a cut is a thirtieth of its frequency wide ... */
#define BW_MIN_HZ   8.0           /* ... but never narrower than this (the low notes) */
#define WIDE_MAX    2             /* a cut at full depth that still howls doubles its width, twice at most */
#define SAME_REL    0.03          /* a howl within 3 % of a cut, or 12 Hz, is that cut's */
#define SAME_HZ     12.0
#define THIRD_SLACK 15.85         /* 12 dB (as a power): how much more of 3f is allowed — a howl that makes an amplifier
                                     clip grows a third harmonic, and a note without a second one is rare */
#define FADE_DB     0.5f          /* a line this much lower than it was at the start of the watch has faded */
#define LIFT_DB_S   3.0f          /* a cut let go comes back up at this rate */
#define FLASH_S     0.8f
#define HOWL_S      1.0f          /* HOWL stays lit this long after a catch */

enum { SET_SENS, SET_DEPTH, SET_HOLD, N_SETS };       /* the ring of encoder 1 */
#define SENS_MAX    5
#define DEPTH_MIN   6.0f
#define DEPTH_MAX   30.0f
#define HOLD_MAX    4
static const float HOLD_S[HOLD_MAX + 1] = { 0.f, 5.f, 10.f, 20.f, 40.f };

/* what each SENS asks: frames in a row, dB above the rest, dB above its harmonics, dB under full scale */
static const struct { int frames; float papr, phpr, floor; } SENS[SENS_MAX + 1] = {
    { 0, 0.f, 0.f, 0.f },
    { 16, 30.f, 36.f, -36.f },
    { 12, 26.f, 32.f, -42.f },
    {  9, 22.f, 28.f, -48.f },
    {  6, 18.f, 24.f, -54.f },
    {  4, 15.f, 20.f, -60.f },
};

typedef struct {
    int    on;
    double hz;
    float  depth;               /* dB cut, positive */
    int    wide;                /* 0, 1, 2: its width doubled that many times */
    float  age;                 /* seconds since the howl was last caught there */
    double b0, b1, b2, a1, a2;
    double z1, z2;
} Notch;

typedef struct {
    Notch  notch[N_NOTCH];
    float  ring[FFT_N];         /* what went OUT, the newest at wpos - 1 */
    uint32_t wpos, hop;
    /* the howl being watched */
    int    cand_n;              /* frames in a row */
    double cand_bin;            /* where */
    float  cand_db[16];         /* its level at each of those frames (a ring, the newest at cand_n - 1) */
    float  howl;                /* time HOWL still shows for this lane */
} Lane;

typedef struct {
    float* port[N_PORTS];
    float  sink;
    double fs, bin_hz;
    const LV2_ControlInputPort_Change_Request* kx;

    Lane   lane[N_CH];
    int    sens, hold;
    float  depth_max;
    SpPort sens_port, depth_port, hold_port;
    float  clear_last;
    double last_hz; float last_depth;

    int    set;
    SpKnob knob[3];
    float  clock, flash;

    /* the analysis: one scratch for the two lanes */
    float  win[FFT_N], tw_c[FFT_HALF], tw_s[FFT_HALF];
    uint16_t rev[FFT_N];
    float  re[FFT_N], im[FFT_N], pw[FFT_HALF + 1];
    int    k_lo, k_hi;
    uint32_t analyses;          /* measure, read by the tests */

    SpScreen scr;
} AntiLarsen;

/* ----------------------------------------------------------- the cuts --- */

/* a peaking filter with a negative gain (RBJ), as wide as Q_MAX allows */
static void notch_set(const AntiLarsen* s, Notch* n)
{
    const double bw = (n->hz / Q_MAX > BW_MIN_HZ ? n->hz / Q_MAX : BW_MIN_HZ) * (double)(1 << n->wide);
    const double q = n->hz / bw;
    const double A = sm_from_db(-(double)n->depth * 0.5);          /* 10^(-depth/40) */
    double sn, cs, alpha, a0;
    sm_sincos(2.0 * SM_PI * n->hz / s->fs, &sn, &cs);
    alpha = sn / (2.0 * q);
    a0 = 1.0 + alpha / A;
    n->b0 = (1.0 + alpha * A) / a0; n->b1 = -2.0 * cs / a0; n->b2 = (1.0 - alpha * A) / a0;
    n->a1 = n->b1;                  n->a2 = (1.0 - alpha / A) / a0;
}

static void clear_all(AntiLarsen* s)
{
    for (int c = 0; c < N_CH; ++c) {
        for (int i = 0; i < N_NOTCH; ++i) s->lane[c].notch[i].on = 0;
        s->lane[c].cand_n = 0; s->lane[c].howl = 0.f;
    }
    s->last_hz = 0.0; s->last_depth = 0.f;
    s->flash = FLASH_S;
}

/* a howl was caught at hz: deepen the cut that is there, or place one */
static void catch_howl(AntiLarsen* s, Lane* l, double hz)
{
    Notch* n = NULL;
    for (int i = 0; i < N_NOTCH && !n; ++i) {
        Notch* m = &l->notch[i];
        const double d = m->hz > hz ? m->hz - hz : hz - m->hz;
        if (m->on && (d < SAME_HZ || d < SAME_REL * m->hz)) n = m;
    }
    if (n) {
        if (n->depth < s->depth_max) n->depth += STEP_DB;
        else if (n->wide < WIDE_MAX) ++n->wide;                    /* as deep as allowed and it still howls: the cut widens */
    } else {
        for (int i = 0; i < N_NOTCH && !n; ++i) if (!l->notch[i].on) n = &l->notch[i];
        if (!n) {                                                  /* all six taken: the one caught longest ago gives its place */
            n = &l->notch[0];
            for (int i = 1; i < N_NOTCH; ++i) if (l->notch[i].age > n->age) n = &l->notch[i];
        }
        n->on = 1; n->hz = hz; n->depth = FIRST_DB; n->wide = 0; n->z1 = n->z2 = 0.0;
    }
    if (n->depth > s->depth_max) n->depth = s->depth_max;
    n->age = 0.f;
    notch_set(s, n);
    l->howl = HOWL_S;
    s->last_hz = n->hz; s->last_depth = n->depth;
}

/* ------------------------------------------------------- the analysis --- */

static void fft(AntiLarsen* s)
{
    float* re = s->re; float* im = s->im;
    for (int i = 0; i < FFT_N; ++i) {
        const int j = s->rev[i];
        if (j > i) { const float t = re[i]; re[i] = re[j]; re[j] = t; }
    }
    memset(im, 0, sizeof s->im);
    for (int len = 2, step = FFT_HALF; len <= FFT_N; len <<= 1, step >>= 1) {
        const int half = len >> 1;
        for (int i = 0; i < FFT_N; i += len)
            for (int k = 0, t = 0; k < half; ++k, t += step) {
                const float wr = s->tw_c[t], wi = -s->tw_s[t];
                const float xr = re[i + k + half] * wr - im[i + k + half] * wi;
                const float xi = re[i + k + half] * wi + im[i + k + half] * wr;
                re[i + k + half] = re[i + k] - xr; im[i + k + half] = im[i + k] - xi;
                re[i + k] += xr;                   im[i + k] += xi;
            }
    }
}

/* the strongest of the bins around k (two each side), inside the half spectrum */
static float around(const AntiLarsen* s, double k)
{
    const int c = (int)(k + 0.5);
    float m = 0.f;
    for (int i = c - 2; i <= c + 2; ++i) if (i >= 1 && i <= FFT_HALF && s->pw[i] > m) m = s->pw[i];
    return m;
}

static void analyse(AntiLarsen* s, Lane* l)
{
    int need = SENS[s->sens].frames;
    int p = s->k_lo, ok;
    double total = 0.0, rest, bin, level;
    float pk;

    for (int i = 0; i < FFT_N; ++i) s->re[i] = l->ring[(l->wpos + (uint32_t)i) & (FFT_N - 1)] * s->win[i];
    fft(s);
    for (int k = 0; k <= FFT_HALF; ++k) s->pw[k] = k < FFT_HALF ? s->re[k] * s->re[k] + s->im[k] * s->im[k] : 0.f;
    for (int k = s->k_lo; k <= s->k_hi; ++k) { total += (double)s->pw[k]; if (s->pw[k] > s->pw[p]) p = k; }
    pk = s->pw[p];
    ++s->analyses;
    if (!(pk > 0.f) || p <= s->k_lo || p >= s->k_hi) { l->cand_n = 0; return; }

    /* where exactly, and how loud: a parabola through the logarithms of the three bins; a sine of
       amplitude 1 under a Hann window gives (N/4)^2 at its bin */
    {
        const double a = sm_log((double)s->pw[p - 1] + 1e-30), b = sm_log((double)pk), c = sm_log((double)s->pw[p + 1] + 1e-30);
        const double den = a - 2.0 * b + c;
        double d = den < -1e-12 ? 0.5 * (a - c) / den : 0.0;
        if (d > 0.5) d = 0.5;
        if (d < -0.5) d = -0.5;
        bin = (double)p + d;
        level = sm_db_pow((double)pk * 16.0 / ((double)FFT_N * (double)FFT_N));
    }
    rest = total;
    for (int k = p - 2; k <= p + 2; ++k) if (k >= s->k_lo && k <= s->k_hi) rest -= (double)s->pw[k];
    rest /= (double)(s->k_hi - s->k_lo + 1 - 5);
    if (rest < 1e-30) rest = 1e-30;

    ok = level > (double)SENS[s->sens].floor && sm_db_pow((double)pk / rest) >= (double)SENS[s->sens].papr;
    if (ok) {                                                      /* no harmonics, and nobody's harmonic */
        const double lim = (double)pk * sm_from_db(-2.0 * (double)SENS[s->sens].phpr);   /* powers: twice the dB */
        if (2.0 * bin <= FFT_HALF - 3 && (double)around(s, 2.0 * bin) > lim) ok = 0;
        if (3.0 * bin <= FFT_HALF - 3 && (double)around(s, 3.0 * bin) > lim * THIRD_SLACK) ok = 0;
        if (bin / 2.0 >= (double)s->k_lo + 3 && (double)around(s, bin / 2.0) > lim) ok = 0;
        if (bin / 3.0 >= (double)s->k_lo + 3 && (double)around(s, bin / 3.0) > lim) ok = 0;
    }
    if (!ok) { l->cand_n = 0; return; }

    {
        const double moved = bin > l->cand_bin ? bin - l->cand_bin : l->cand_bin - bin;
        if (l->cand_n > 0 && moved < 1.0) ++l->cand_n; else l->cand_n = 1;       /* the same line as the frame before, or a new one */
        l->cand_bin = bin;
        l->cand_db[(l->cand_n - 1) & 15] = (float)level;
    }
    {   /* a line that sits on a cut has been judged a howl once already: half as long is enough to deepen it */
        const double hz = bin * s->bin_hz;
        for (int i = 0; i < N_NOTCH; ++i) {
            const Notch* m = &l->notch[i];
            const double d = m->hz > hz ? m->hz - hz : hz - m->hz;
            if (m->on && (d < SAME_HZ || d < SAME_REL * m->hz)) { need = (need + 1) / 2; break; }
        }
        /* long enough — and over that time it has not faded: a note that dies away is lower now than it was */
        if (l->cand_n >= need && (float)level >= l->cand_db[(l->cand_n - need) & 15] - FADE_DB) {
            catch_howl(s, l, hz);
            l->cand_n = 0;                                         /* what is left of it after the cut is judged afresh */
        }
    }
}

/* the cuts nobody confirmed for HOLD seconds come back up, then go */
static void let_go(AntiLarsen* s, Lane* l, float frame_s)
{
    const float hold = HOLD_S[s->hold];
    for (int i = 0; i < N_NOTCH; ++i) {
        Notch* n = &l->notch[i];
        if (!n->on) continue;
        n->age += frame_s;
        if (hold > 0.f && n->age > hold) {
            n->depth -= LIFT_DB_S * frame_s;
            if (n->depth < 0.5f) n->on = 0; else notch_set(s, n);
        }
    }
}

/* --------------------------------------------------------- the picture --- */

#define AX_X0   10                 /* the frequency axis: 118 columns, logarithmic, F_LOW .. F_HIGH */
#define AX_W    118
#define LANE_H  20
#define STALK   15                 /* rows a cut of DEPTH_MAX hangs */

static int ax_x(double hz)
{
    const double f = sm_log(hz / F_LOW) / sm_log(F_HIGH / F_LOW);
    const int x = AX_X0 + (int)(f * (double)(AX_W - 1) + 0.5);
    return x < AX_X0 ? AX_X0 : x > AX_X0 + AX_W - 1 ? AX_X0 + AX_W - 1 : x;
}
static void fmt_hz(char out[16], double hz)
{
    if (hz < 1000.0) snprintf(out, 16, "%d", (int)(hz + 0.5));
    else { const int t = (int)(hz / 10.0 + 0.5); snprintf(out, 16, "%d.%02dK", t / 100, t % 100); }
}

static void render(AntiLarsen* s)
{
    static const char* const SETN[N_SETS] = { "SENS", "DEPTH", "HOLD" };
    RuCanvas c;
    char val[16], mid[24];
    int cuts = 0, howl = 0;
    ru_begin(&c, s->scr.cur, NULL);

    if (s->set == SET_SENS) { if (s->sens) snprintf(val, sizeof val, "%d", s->sens); else snprintf(val, sizeof val, "OFF"); }
    else if (s->set == SET_DEPTH) snprintf(val, sizeof val, "-%d DB", (int)(s->depth_max + 0.5f));
    else if (s->hold) snprintf(val, sizeof val, "%d S", (int)HOLD_S[s->hold]); else snprintf(val, sizeof val, "LOCK");
    {
        const char* const name[3] = { SETN[s->set], val, "CLEAR" };
        const int lit[3] = { 1, 0, s->flash > 0.f };
        sk_top(&c, name, lit);
    }
    for (int ch = 0; ch < N_CH; ++ch) {
        const Lane* l = &s->lane[ch];
        const int y0 = SK_ROW_Y + ch * LANE_H;
        char nm[2] = { (char)('1' + ch), 0 };
        if (l->howl > 0.f) { ru_rect(&c, 0, y0, 8, 10, RU_LIT); howl = 1; }          /* the lane that just caught one */
        ru_text(&c, RU_F5, 2, y0 + 1, nm, l->howl > 0.f ? RU_DARK : RU_LIT);
        ru_rect(&c, AX_X0, y0 + 2, AX_W, 1, RU_LIT);                                /* the axis, with 100 Hz, 1 k and 10 k marked above */
        ru_rect(&c, ax_x(100.0), y0, 1, 2, RU_LIT); ru_rect(&c, ax_x(1000.0), y0, 1, 2, RU_LIT); ru_rect(&c, ax_x(10000.0), y0, 1, 2, RU_LIT);
        for (int i = 0; i < N_NOTCH; ++i) {
            const Notch* n = &l->notch[i];
            int len, x;
            if (!n->on) continue;
            ++cuts;
            len = 2 + (int)((float)(STALK - 2) * n->depth / DEPTH_MAX + 0.5f);
            x = ax_x(n->hz);
            ru_rect(&c, x, y0 + 3, 1, len, RU_LIT);                                 /* a cut hangs from the axis, as long as it is deep */
            ru_rect(&c, x - 1, y0 + 2 + len, 3, 1, RU_LIT);
        }
    }
    if (s->last_hz > 0.0) { char hz[16]; fmt_hz(hz, s->last_hz); snprintf(mid, sizeof mid, "%s -%d", hz, (int)(s->last_depth + 0.5f)); } else mid[0] = 0;
    snprintf(val, sizeof val, cuts == 1 ? "%d CUT" : "%d CUTS", cuts);
    sk_status(&c, val, mid, howl ? "HOWL" : "", howl);
}

/* ------------------------------------------------------------- the run --- */

static LV2_Handle instantiate(const LV2_Descriptor* d, double rate, const char* path, const LV2_Feature* const* features)
{
    AntiLarsen* s = (AntiLarsen*)calloc(1, sizeof(AntiLarsen));
    (void)d; (void)path;
    if (!s) return NULL;
    s->fs = rate; s->bin_hz = rate / (double)FFT_N;
    for (int i = 0; i < N_PORTS; ++i) s->port[i] = &s->sink;
    for (int i = 0; features && features[i]; ++i) {
        if (!strcmp(features[i]->URI, LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI))
            s->kx = (const LV2_ControlInputPort_Change_Request*)features[i]->data;
        sp_feature(&s->scr, features[i]);
    }
    for (int k = 0; k < 3; ++k) sp_knob_init(&s->knob[k]);
    s->sens = 3; s->depth_max = 18.f; s->hold = 0;
    for (int i = 0; i < FFT_N; ++i) {
        double sn, cs; int r = 0;
        sm_sincos(2.0 * SM_PI * (double)i / (double)FFT_N, &sn, &cs);
        s->win[i] = (float)(0.5 - 0.5 * cs);
        if (i < FFT_HALF) { s->tw_c[i] = (float)cs; s->tw_s[i] = (float)sn; }
        for (int b = 0, v = i; b < 11; ++b, v >>= 1) r = (r << 1) | (v & 1);
        s->rev[i] = (uint16_t)r;
    }
    s->k_lo = (int)(F_LOW / s->bin_hz) + 1;
    s->k_hi = (int)((F_HIGH < 0.45 * rate ? F_HIGH : 0.45 * rate) / s->bin_hz);
    if (s->k_hi > FFT_HALF - 2) s->k_hi = FFT_HALF - 2;
    s->lane[1].hop = HOP / 2;                                       /* the two lanes are never analysed in the same block */
    return s;
}

static void connect_port(LV2_Handle h, uint32_t i, void* data)
{
    AntiLarsen* s = (AntiLarsen*)h;
    if (i < N_PORTS) s->port[i] = data ? (float*)data : &s->sink;
}

static void run(LV2_Handle h, uint32_t n)
{
    AntiLarsen* s = (AntiLarsen*)h;
    const float dt = (float)((double)n / s->fs), frame_s = (float)((double)HOP / s->fs);
    if (n == 0) return;
    s->clock += dt;
    if (s->flash > 0.f) s->flash -= dt;

    /* the settings: a port that changed wins; the encoders ask the host to move the ports */
    if (sp_port_news(&s->sens_port, *s->port[P_SENS], dt)) {
        const int v = (int)(*s->port[P_SENS] + 0.5f);
        s->sens = v < 0 ? 0 : v > SENS_MAX ? SENS_MAX : v;
    }
    if (sp_port_news(&s->depth_port, *s->port[P_DEPTH], dt)) {
        const float v = *s->port[P_DEPTH];
        s->depth_max = v < DEPTH_MIN ? DEPTH_MIN : v > DEPTH_MAX ? DEPTH_MAX : v;
    }
    if (sp_port_news(&s->hold_port, *s->port[P_HOLD], dt)) {
        const int v = (int)(*s->port[P_HOLD] + 0.5f);
        s->hold = v < 0 ? 0 : v > HOLD_MAX ? HOLD_MAX : v;
    }
    {
        const float r = *s->port[P_CLEAR];
        if (r > 0.5f && !(s->clear_last > 0.5f)) {
            clear_all(s);
            if (s->kx && s->kx->request_change) s->kx->request_change(s->kx->handle, P_CLEAR, 0.f);   /* a real push button: it comes back */
        }
        s->clear_last = r;
    }
    {
        int fast;
        const int d1 = sp_detents(&s->knob[0], *s->port[P_ENC1], s->clock, &fast);
        const int d2 = sp_detents(&s->knob[1], *s->port[P_ENC2], s->clock, &fast);
        const int d3 = sp_detents(&s->knob[2], *s->port[P_ENC3], s->clock, &fast);
        if (d1) {                                                                /* 1: the setting; the ring stops at its ends */
            int p = s->set + (d1 > 0 ? 1 : -1);
            s->set = p < 0 ? 0 : p > N_SETS - 1 ? N_SETS - 1 : p;
        }
        if (d2 && s->set == SET_SENS) {                                          /* 2: its value, a step a gesture */
            int v = s->sens + (d2 > 0 ? 1 : -1); v = v < 0 ? 0 : v > SENS_MAX ? SENS_MAX : v;
            if (v != s->sens) { s->sens = v; sp_port_ask(&s->sens_port, s->kx, P_SENS, (float)v); }
        } else if (d2 && s->set == SET_DEPTH) {
            float v = s->depth_max + (d2 > 0 ? STEP_DB : -STEP_DB); v = v < DEPTH_MIN ? DEPTH_MIN : v > DEPTH_MAX ? DEPTH_MAX : v;
            if (v != s->depth_max) { s->depth_max = v; sp_port_ask(&s->depth_port, s->kx, P_DEPTH, v); }
        } else if (d2) {
            int v = s->hold + (d2 > 0 ? 1 : -1); v = v < 0 ? 0 : v > HOLD_MAX ? HOLD_MAX : v;
            if (v != s->hold) { s->hold = v; sp_port_ask(&s->hold_port, s->kx, P_HOLD, (float)v); }
        }
        if (d3) clear_all(s);                                                    /* 3: CLEAR, whichever way it turns */
    }

    for (int ch = 0; ch < N_CH; ++ch) {
        Lane* l = &s->lane[ch];
        const float* in = s->port[P_IN1 + 2 * ch];
        float* out = s->port[P_OUT1 + 2 * ch];
        if (l->howl > 0.f) l->howl -= dt;
        for (uint32_t k = 0; k < n; ++k) {
            const float x = in[k];
            float y = x;
            int cut = 0;
            for (int i = 0; i < N_NOTCH; ++i) {
                Notch* q = &l->notch[i];
                if (!q->on) continue;
                {
                    const double v = cut ? (double)y : (double)x, w = q->b0 * v + q->z1;
                    q->z1 = q->b1 * v - q->a1 * w + q->z2;
                    q->z2 = q->b2 * v - q->a2 * w;
                    y = (float)w; cut = 1;
                }
            }
            out[k] = y;                                                          /* with no cut in place, y is x itself */
            l->ring[l->wpos] = y; l->wpos = (l->wpos + 1) & (FFT_N - 1);
            if (++l->hop >= HOP) {
                l->hop = 0;
                if (s->sens > 0) analyse(s, l); else l->cand_n = 0;
                let_go(s, l, frame_s);
            }
        }
        for (int i = 0; i < N_NOTCH; ++i) {                                      /* a filter left to ring down into nothing: stop it there */
            Notch* q = &l->notch[i];
            if (q->z1 < 1e-30 && q->z1 > -1e-30) q->z1 = 0.0;
            if (q->z2 < 1e-30 && q->z2 > -1e-30) q->z2 = 0.0;
        }
    }
    {
        int cuts = 0;
        for (int ch = 0; ch < N_CH; ++ch) for (int i = 0; i < N_NOTCH; ++i) cuts += s->lane[ch].notch[i].on;
        *s->port[P_COUNT] = (float)cuts;
        *s->port[P_LAST] = (float)s->last_hz;
    }

    if (sp_due(&s->scr, dt)) { render(s); sp_send(&s->scr); }
}

static void cleanup(LV2_Handle h) { free(h); }

static void widget_shown(LV2_Handle h, const char* symbol, ALABS_HMI_Widget w, const ALABS_HMI_WidgetArea* area)
{
    sp_shown(&((AntiLarsen*)h)->scr, symbol, w, area);
}
static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget w) { sp_hidden(&((AntiLarsen*)h)->scr, w); }
static const ALABS_HMI_WidgetNotification widget_iface = { sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden };

static const void* extension_data(const char* uri)
{
    if (!strcmp(uri, ALABS_HMI__WidgetNotification)) return &widget_iface;
    return NULL;
}

static const LV2_Descriptor desc = { PLUGIN_URI, instantiate, connect_port, NULL, run, NULL, cleanup, extension_data };

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t i) { return i == 0 ? &desc : NULL; }

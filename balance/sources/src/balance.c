/* Balance — a page of level meters for the MOD Dwarf, made for a sub-page: no footswitch.
 *
 * Three lanes pass through untouched (in N -> out N, sample for sample): put GUITAR and VOICE where the
 * two instruments are finished, MIX on what leaves for the PA. The page says how loud each one is, and
 * above all how far VOICE sits from GUITAR — the balance, the thing a player alone on stage cannot hear
 * from where he stands.
 *
 *   NOW    what is being played: RMS over about a third of a second, and the peak, held two seconds.
 *   SONG   since the last RESET: the average RMS of what was actually played (the silences are not
 *          counted: a block under -50 dB does not enter the average), and the highest peak.
 *
 * Levels are dB under full scale INSIDE the Dwarf (0 dB = a sample of 1.0). OVER lights when a sample
 * reached 1.0 on a lane since the last RESET: on MIX that is the converter clipping; on the two others it
 * only says the level is very high at that point of the chain. This is plain RMS, not LUFS.
 *
 * The three encoders only turn:  1 chooses the setting (VIEW, TARGET),  2 sets it,  3 is RESET.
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
#define BUILD_TAG "BALANCE_BUILD0_NATIVE"
#endif
__attribute__((used)) static const volatile char build_tag[] = "BUILD_TAG=" BUILD_TAG;

#define PLUGIN_URI "http://moddevices.com/plugins/remy/balance"

/* The ports. Only ever added at the end; never renamed, never removed. */
enum {
    P_IN1 = 0, P_OUT1,              /*  0, 1  guitar */
    P_IN2, P_OUT2,                  /*  2, 3  voice */
    P_IN3, P_OUT3,                  /*  4, 5  mix */
    P_ENC1, P_ENC2, P_ENC3,         /*  6..8  the three encoders of the sub-page (read by detents) */
    P_VIEW,                         /*  9     0 NOW, 1 SONG */
    P_TARGET,                       /* 10     the level aimed at, dB: a line across the bars */
    P_RESET,                        /* 11     momentary: forget the peaks, the averages, OVER */
    P_LVL1, P_LVL2, P_LVL3,         /* 12..14 out: the level shown for each lane, dB (-90: nothing) */
    P_DIFF,                         /* 15     out: VOICE minus GUITAR, dB */
    P_OVER,                         /* 16     out: 1 when a lane reached full scale since RESET */
    N_PORTS
};

#define N_LANES     3
enum { VIEW_NOW, VIEW_SONG, N_VIEWS };
enum { SET_VIEW, SET_TARGET, N_SETS };          /* the ring of encoder 1 */

#define NOW_TAU_S     0.30      /* the window of NOW */
#define PEAK_HOLD_S   2.0f      /* NOW: the peak stays this long, then falls */
#define PEAK_FALL_DB  20.0      /* ... at this many dB a second */
#define GATE_MS       1.0e-5    /* SONG: a block quieter than -50 dB is a silence */
#define NOTHING_DB    -70.0f    /* under this the page writes nothing */
#define SCALE_DB      54.0f     /* the bars run from -54 to 0 */
#define TARGET_MIN    -30.0f
#define TARGET_MAX    -6.0f
#define FLASH_S       0.8f      /* RESET stays lit this long */

typedef struct {
    double ms_now;              /* NOW: the mean square, smoothed */
    double sum; double count;   /* SONG: the squares and the samples that entered the average */
    float  hold, hold_age;      /* NOW: the held peak (linear) and its age */
    float  top;                 /* SONG: the highest peak */
    int    over;                /* a sample reached 1.0 since RESET */
    float  rms_db, peak_db;     /* what the page shows (NOTHING_DB - 1 : nothing) */
} Lane;

typedef struct {
    float* port[N_PORTS];
    float  sink;
    double fs;
    const LV2_ControlInputPort_Change_Request* kx;

    Lane   lane[N_LANES];
    int    view;                /* VIEW_NOW / VIEW_SONG */
    float  target_db;
    SpPort view_port, target_port;
    float  reset_last;
    double song_s;              /* time since the last RESET */

    int    set;                 /* the setting encoder 1 points at */
    SpKnob knob[3];
    float  clock;               /* for the encoders */
    float  flash;               /* time RESET still shows */

    uint32_t coef_n; double a_now, fall;   /* per-block coefficients, for a block of coef_n samples */
    SpScreen scr;
} Balance;

/* --------------------------------------------------------- the picture --- */

static void fmt_db(char out[12], float db, int sign)
{
    const int t = db < 0.f ? (int)(0.5f - db * 10.f) : (int)(db * 10.f + 0.5f);
    if (db < NOTHING_DB) { snprintf(out, 12, "--"); return; }
    snprintf(out, 12, "%s%d.%d", t == 0 ? "" : db < 0.f ? "-" : sign ? "+" : "", t / 10, t % 10);
}

static void render(Balance* s)
{
    static const char* const NAME[N_LANES] = { "GTR", "VOX", "MIX" };
    RuCanvas c;
    char val[16], tgt[12];
    const int bx = 22, bw = 74;                                   /* the bars: 72 lit columns for 54 dB */
    int any_over = 0;
    ru_begin(&c, s->scr.cur, NULL);

    snprintf(tgt, sizeof tgt, "%d DB", (int)(s->target_db - 0.5f));
    {
        const char* const name[3] = { s->set == SET_VIEW ? "VIEW" : "TARGET",
                                      s->set == SET_VIEW ? (s->view == VIEW_NOW ? "NOW" : "SONG") : tgt, "RESET" };
        const int lit[3] = { 1, 0, s->flash > 0.f };
        sk_top(&c, name, lit);
    }
    for (int i = 0; i < N_LANES; ++i) {
        const Lane* l = &s->lane[i];
        const int y = SK_ROW_Y + i * SK_ROW_H;
        any_over |= l->over;
        if (l->over) ru_rect(&c, 0, y, 20, SK_ROW_H - 1, RU_LIT);  /* a lane that reached full scale: its name is lit */
        ru_text(&c, RU_F5, 1, y + 1, NAME[i], l->over ? RU_DARK : RU_LIT);
        sk_bar(&c, bx, y + 1, bw, 7, l->rms_db < NOTHING_DB ? 0.f : (l->rms_db + SCALE_DB) / SCALE_DB);
        if (l->peak_db >= NOTHING_DB) {                             /* the peak: a tick that stands out of the bar, or cuts it */
            float f = (l->peak_db + SCALE_DB) / SCALE_DB; if (f < 0.f) f = 0.f; if (f > 1.f) f = 1.f;
            ru_rect(&c, bx + 1 + (int)((float)(bw - 3) * f), y + 2, 1, 5, RU_INVERT);
        }
        fmt_db(val, l->rms_db, 0);
        ru_text(&c, RU_F5, RU_W - ru_width(RU_F5, val), y + 1, val, RU_LIT);
    }
    {   /* the target: a dotted line down the three bars */
        const float f = (s->target_db + SCALE_DB) / SCALE_DB;
        const int x = bx + 1 + (int)((float)(bw - 3) * f);
        for (int y = SK_ROW_Y; y < SK_ROW_Y + N_LANES * SK_ROW_H - 1; y += 2) ru_px(&c, x, y, RU_INVERT);
    }
    {   /* the balance: how far the voice sits from the guitar */
        const Lane* g = &s->lane[0]; const Lane* v = &s->lane[1];
        const int y = SK_ROW_Y + N_LANES * SK_ROW_H;
        ru_dots(&c, 0, 0, y - 1, RU_W);
        ru_text(&c, RU_F5, 1, y + 1, "VOX-GTR", RU_LIT);
        if (g->rms_db < NOTHING_DB || v->rms_db < NOTHING_DB) snprintf(val, sizeof val, "--");
        else { char d[12]; fmt_db(d, v->rms_db - g->rms_db, 1); snprintf(val, sizeof val, "%s DB", d); }
        ru_text(&c, RU_F5, RU_W - ru_width(RU_F5, val), y + 1, val, RU_LIT);
    }
    {
        const int sec = (int)s->song_s;
        if (s->view == VIEW_SONG) snprintf(val, sizeof val, "%d:%02d", sec / 60 > 99 ? 99 : sec / 60, sec % 60); else val[0] = 0;
        sk_status(&c, s->view == VIEW_NOW ? "NOW" : "SONG", val, any_over ? "OVER" : "", any_over);
    }
}

/* ------------------------------------------------------------- the run --- */

static void reset(Balance* s)
{
    for (int i = 0; i < N_LANES; ++i) {
        Lane* l = &s->lane[i];
        l->sum = 0.0; l->count = 0.0; l->top = 0.f; l->over = 0; l->hold = 0.f; l->hold_age = 0.f;
    }
    s->song_s = 0.0;
    s->flash = FLASH_S;
}

static LV2_Handle instantiate(const LV2_Descriptor* d, double rate, const char* path, const LV2_Feature* const* features)
{
    Balance* s = (Balance*)calloc(1, sizeof(Balance));
    (void)d; (void)path;
    if (!s) return NULL;
    s->fs = rate;
    for (int i = 0; i < N_PORTS; ++i) s->port[i] = &s->sink;
    for (int i = 0; features && features[i]; ++i) {
        if (!strcmp(features[i]->URI, LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI))
            s->kx = (const LV2_ControlInputPort_Change_Request*)features[i]->data;
        sp_feature(&s->scr, features[i]);
    }
    for (int k = 0; k < 3; ++k) sp_knob_init(&s->knob[k]);
    s->target_db = -18.f;
    for (int i = 0; i < N_LANES; ++i) s->lane[i].rms_db = s->lane[i].peak_db = NOTHING_DB - 1.f;
    return s;
}

static void connect_port(LV2_Handle h, uint32_t i, void* data)
{
    Balance* s = (Balance*)h;
    if (i < N_PORTS) s->port[i] = data ? (float*)data : &s->sink;
}

static void run(LV2_Handle h, uint32_t n)
{
    Balance* s = (Balance*)h;
    const float dt = (float)((double)n / s->fs);
    if (n == 0) return;
    if (n != s->coef_n) {
        s->coef_n = n;
        s->a_now = sm_exp(-(double)dt / NOW_TAU_S);
        s->fall = sm_from_db(-PEAK_FALL_DB * (double)dt);
    }
    s->clock += dt;
    if (s->flash > 0.f) s->flash -= dt;

    /* the settings: a port that changed wins; the encoders ask the host to move the ports */
    if (sp_port_news(&s->view_port, *s->port[P_VIEW], dt)) s->view = *s->port[P_VIEW] > 0.5f ? VIEW_SONG : VIEW_NOW;
    if (sp_port_news(&s->target_port, *s->port[P_TARGET], dt)) {
        float t = *s->port[P_TARGET];
        s->target_db = t < TARGET_MIN ? TARGET_MIN : t > TARGET_MAX ? TARGET_MAX : t;
    }
    {
        const float r = *s->port[P_RESET];
        if (r > 0.5f && !(s->reset_last > 0.5f)) {
            reset(s);
            if (s->kx && s->kx->request_change) s->kx->request_change(s->kx->handle, P_RESET, 0.f);   /* a real push button: it comes back */
        }
        s->reset_last = r;
    }
    {
        int fast;
        const int d1 = sp_detents(&s->knob[0], *s->port[P_ENC1], s->clock, &fast);
        const int d2 = sp_detents(&s->knob[1], *s->port[P_ENC2], s->clock, &fast);
        const int d3 = sp_detents(&s->knob[2], *s->port[P_ENC3], s->clock, &fast);
        if (d1) s->set = d1 > 0 ? SET_TARGET : SET_VIEW;                         /* 1: the setting; the ring has two stops, it does not loop */
        if (d2 && s->set == SET_VIEW) {                                          /* 2: its value. VIEW: right is SONG */
            const int v = d2 > 0 ? VIEW_SONG : VIEW_NOW;
            if (v != s->view) { s->view = v; sp_port_ask(&s->view_port, s->kx, P_VIEW, (float)v); }
        } else if (d2) {                                                         /* TARGET: a dB a detent */
            float t = s->target_db + (float)d2;
            t = t < TARGET_MIN ? TARGET_MIN : t > TARGET_MAX ? TARGET_MAX : t;
            if (t != s->target_db) { s->target_db = t; sp_port_ask(&s->target_port, s->kx, P_TARGET, t); }
        }
        if (d3) reset(s);                                                        /* 3: RESET, whichever way it turns */
    }

    /* the three lanes: measured, and passed through untouched */
    s->song_s += (double)dt;
    for (int i = 0; i < N_LANES; ++i) {
        Lane* l = &s->lane[i];
        const float* in = s->port[P_IN1 + 2 * i];
        float* out = s->port[P_OUT1 + 2 * i];
        double sq = 0.0; float pk = 0.f;
        if (in == &s->sink) {                                                   /* a host that left the input unconnected */
            l->rms_db = l->peak_db = NOTHING_DB - 1.f;
            if (out != &s->sink) memset(out, 0, n * sizeof(float));
            continue;
        }
        for (uint32_t k = 0; k < n; ++k) {
            const float x = in[k], a = x < 0.f ? -x : x;
            sq += (double)x * (double)x;
            if (a > pk) pk = a;
        }
        if (out != in && out != &s->sink) memcpy(out, in, n * sizeof(float));
        {
            const double mean = sq / (double)n;
            l->ms_now = s->a_now * l->ms_now + (1.0 - s->a_now) * mean;
            if (mean > GATE_MS) { l->sum += sq; l->count += (double)n; }
        }
        if (pk >= l->hold) { l->hold = pk; l->hold_age = 0.f; }
        else if ((l->hold_age += dt) > PEAK_HOLD_S) l->hold *= (float)s->fall;
        if (pk > l->top) l->top = pk;
        if (pk >= 1.0f) l->over = 1;
        {
            const double ms = s->view == VIEW_NOW ? l->ms_now : (l->count > 0.0 ? l->sum / l->count : 0.0);
            const double p = s->view == VIEW_NOW ? (double)l->hold : (double)l->top;
            l->rms_db = ms > 1e-12 ? (float)sm_db_pow(ms) : NOTHING_DB - 1.f;
            l->peak_db = p > 1e-6 ? (float)sm_db_pow(p * p) : NOTHING_DB - 1.f;
        }
    }
    {
        int over = 0;
        for (int i = 0; i < N_LANES; ++i) {
            const float v = s->lane[i].rms_db;
            *s->port[P_LVL1 + i] = v < NOTHING_DB ? -90.f : v > 6.f ? 6.f : v;
            over |= s->lane[i].over;
        }
        *s->port[P_DIFF] = s->lane[0].rms_db < NOTHING_DB || s->lane[1].rms_db < NOTHING_DB ? 0.f : s->lane[1].rms_db - s->lane[0].rms_db;
        *s->port[P_OVER] = over ? 1.f : 0.f;
    }

    if (sp_due(&s->scr, dt)) { render(s); sp_send(&s->scr); }
}

static void cleanup(LV2_Handle h) { free(h); }

static void widget_shown(LV2_Handle h, const char* symbol, ALABS_HMI_Widget w, const ALABS_HMI_WidgetArea* area)
{
    sp_shown(&((Balance*)h)->scr, symbol, w, area);
}
static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget w) { sp_hidden(&((Balance*)h)->scr, w); }
static const ALABS_HMI_WidgetNotification widget_iface = { sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden };

static const void* extension_data(const char* uri)
{
    if (!strcmp(uri, ALABS_HMI__WidgetNotification)) return &widget_iface;
    return NULL;
}

static const LV2_Descriptor desc = { PLUGIN_URI, instantiate, connect_port, NULL, run, NULL, cleanup, extension_data };

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t i) { return i == 0 ? &desc : NULL; }

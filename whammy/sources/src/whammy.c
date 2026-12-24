/*
 * Stage Whammy - foot-controlled pitch bend for MOD Dwarf (simplified)
 *
 * Design rules (validated with Remy):
 *  - 7 momentary foot buttons: HIGH x3 (+12), LOW x3 (-12), UNI.
 *    The triplets are the SAME bend on different pages, so a page change
 *    never costs the gesture; first pressed wins, the rest are ignored
 *  - UNI direction chosen by TARGET encoder port (High/Low scale points),
 *    STEP TGT foot port (toggles), or the direct selectors SEL HI / SEL LO
 *    (stateless: press it and you KNOW what is armed)
 *  - Footswitches have TWO lines (name + value, corrected 2026-08-12):
 *    during a bend the NAME line carries the animated bar (Remy wants
 *    the animation up there) and the value line names the direction;
 *    at rest the name comes back and the value shows the rest bar
 *  - Rise/Fall times 0..3000 ms (0 = instant) + a global TIME knob that
 *    sets both; the last manipulated control has the last word
 *  - Grain window is locked to an EVEN multiple of the detected string
 *    period, so both grains splice in phase and the comb warble of a
 *    free-running granular shifter disappears (same trick as the octaver)
 *  - RANGE selects 1 or 2 octaves; the ramp still spans the whole travel
 *  - Ramp is linear in semitones
 *  - Switch label bar per direction: high fills from empty, low empties
 *    from full. Shared PROGRESS encoder keeps convention B (rest at mid)
 *  - True bypass at progress 0: out == in sample for sample
 *  - Screen budget: 25 msg/s sustained, burst reserve refilled on new
 *    addressings, priority = active bar, its LED, indicator, the rest
 *  - A drawn page (build 15, whammy-screen.h): the two bends as shapes in
 *    time with their times, the bend itself on a gauge, the two feet.
 *    Its three encoders are relative: encoder 1 walks four fields (DOWN
 *    octave, DOWN times, UP times, UP octave) and arms the side of the
 *    field; encoder 2 sets the go time or flips the octave; encoder 3 the
 *    back time. Each is put back in the middle after a turn, through the
 *    host's port-change request; the times and octaves chosen are asked
 *    of the host the same way, so the pedalboard keeps them
 *  - A second engine (build 19, poly.h): TONE3000's spliced delay line,
 *    for chords. Chosen by ENGINE, taken up only when no bend is on
 *  - libc only, no libm, GLIBC <= 2.17
 */

#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>      /* sqrt, floor, ceil only: the compiler turns them into instructions, no libm is linked */

#include <lv2/core/lv2.h>
#include "lv2-hmi.h"
#include "control-input-port-change-request.h"
#include "whammy-screen-types.h"

/* grep -ao 'BUILD[0-9]*' finds this on both sides */
#ifndef BUILD_TAG
#define BUILD_TAG "STAGE_WHAMMY_BUILD0_AARCH64_00000000"   /* the Makefile gives the real one */
#endif
static const char build_tag[] = "BUILD_TAG=" BUILD_TAG;
const char* stage_whammy_build_tag(void) { return build_tag; }

#define PLUGIN_URI "http://moddevices.com/plugins/remy/stage-whammy"

/* ---------------------------------------------------------------- ports -- */

enum {
    P_IN = 0,
    P_OUT,
    P_WHAM_HI,   /* momentary, +1 octave */
    P_WHAM_LO,   /* momentary, -1 octave */
    P_WHAM_UNI,  /* momentary, direction = TARGET/STEP TGT */
    P_STEP_TGT,  /* toggled (NOT momentary): any change flips High/Low */
    P_TARGET,    /* scale points 0=High 1=Low (firmware-drawn label) */
    P_PROGRESS,  /* display carrier for the indicator bar, value ignored */
    P_RISE_MS,   /* 0..3000 */
    P_FALL_MS,   /* 0..3000 */
    P_TIME_MS,   /* 0..3000, sets BOTH; last manipulated wins */
    P_DRY,       /* 0..100 % */
    /* BUILD4 additions - new ports go at the END, never in the middle
       (changing port identity under an existing pedalboard has already
       bricked the machine at boot) */
    P_SEL_HI,    /* toggled: any change arms High, no bend */
    P_SEL_LO,    /* toggled: any change arms Low, no bend */
    /* BUILD6: duplicate wham buttons so the same bend can sit on
       several pages at once. New ports at the END, never in the middle. */
    P_WHAM_HI2,
    P_WHAM_HI3,
    P_WHAM_LO2,
    P_WHAM_LO3,
    /* BUILD7: 1 or 2 octaves, and the period-synced engine */
    P_RANGE,     /* scale points: 0 = 1 octave, 1 = 2 octaves */
    /* BUILD8: the low bend wants its own timing (a dive usually wants to
       be slower than a lift). RISE/FALL now describe the HIGH side and
       these two the LOW side; TIME BOTH still sets all four. */
    P_RISE_LO,
    P_FALL_LO,
    /* BUILD13: the low side gets its own octave range, and a control
       OUTPUT so the web icon can draw a live bend meter (an output port
       never shows up in the settings panel, so it costs nothing there) */
    P_RANGE_LO,
    P_POSITION,  /* output, -1 .. +1 */
    /* BUILD15: the drawn screen and its three encoders (relative: the
       plugin puts each back in the middle after a turn) */
    P_SCR_SIDE,  /* encoder 1: walks the four fields */
    P_SCR_GO,    /* encoder 2: the time to reach the end, or the octave */
    P_SCR_BACK,  /* encoder 3: the time to come back */
    P_PN_SHOW,   /* show the page's name when the page appears */
    P_PN1_0,     /* 27..42: the page's name, one character a port */
    P_PN1_15 = P_PN1_0 + 15,
    /* BUILD19: a second engine, TONE3000's spliced delay line (poly.h) */
    P_ENGINE,    /* scale points: 0 = Grain, 1 = Poly */
    P_COUNT
};

#define N_BTN 7      /* wham buttons: HI x3, LO x3, UNI */
#define N_LED 9      /* the 7 wham + SEL HI + SEL LO */

/* button slot -> port. Slot order is stable; ports 14..17 were appended
   in BUILD6 so existing pedalboards keep their port identities. */
static const int btn_port[N_BTN] = {
    P_WHAM_HI, P_WHAM_HI2, P_WHAM_HI3,
    P_WHAM_LO, P_WHAM_LO2, P_WHAM_LO3,
    P_WHAM_UNI
};

/* direction per slot: +1 high, -1 low, 0 = follow the armed side */
static const float btn_dir[N_BTN] = { +1, +1, +1, -1, -1, -1, 0 };

/* LED slot -> port: the 7 buttons in slot order, then the 2 selectors */
static const int led_port[N_LED] = {
    P_WHAM_HI, P_WHAM_HI2, P_WHAM_HI3,
    P_WHAM_LO, P_WHAM_LO2, P_WHAM_LO3,
    P_WHAM_UNI, P_SEL_HI, P_SEL_LO
};

/* rest labels, 7 chars max, CAPS, ASCII only (screen has no lowercase,
 * accents kill the label - measured with dwarf-probe) */
static const char* btn_rest_label[N_BTN] = {
    "WHAM HI", "WHAM H2", "WHAM H3",
    "WHAM LO", "WHAM L2", "WHAM L3",
    "WHAM U"
};

/* screen budget: ~25 messages/s sustained, with a burst reserve so a
   fresh page (LEDs + labels + encoder) paints at once instead of
   trickling in over half a second */
#define SCREEN_RATE  25.0f
#define SCREEN_BURST 20.0f

/* --------------------------------------------------------- math, no libm -- */

static inline float f_abs(float x) { return x < 0.0f ? -x : x; }

/* 2^x for x in about [-3,3]; poly on [0,1) + exponent add. err < 3e-6 rel */
static inline float fast_exp2(float x)
{
    int i = (int)x;
    if (x < (float)i) --i;
    const float f = x - (float)i;
    float p = 1.0f + f * (0.69314718f + f * (0.24022650f + f * (0.05550411f
                  + f * (0.00961813f + f * 0.00133336f))));
    union { float f; uint32_t u; } v;
    v.f = p;
    v.u += ((uint32_t)i) << 23;   /* adjust exponent, |i| <= 3 is safe */
    return v.f;
}

/* smoothstep */
static inline float sstep(float t) { return t * t * (3.0f - 2.0f * t); }

static float clampf(float x, float lo, float hi)
{ return x < lo ? lo : (x > hi ? hi : x); }

/* ------------------------------------------------------------------ state -- */

#include "poly.h"

typedef enum { ST_BYPASS = 0, ST_FADE_IN, ST_ACTIVE, ST_FADE_OUT } EngineState;

typedef struct {
    /* ports */
    const float* in;
    float*       out;
    float*       pos_out;         /* control output, NULL when unconnected */
    const float* port[P_COUNT];

    /* engine */
    float*   ring;
    uint32_t ring_size;
    uint32_t ring_mask;
    uint32_t wr;
    float    win;                 /* current grain window, samples */
    float    inv_win;
    float    win_pending;         /* applied at the next grain boundary */
    float    win_min, win_max;
    float    phi;
    double   sr;

    /* period tracker: autocorrelation on a x4 decimated copy */
    float*   dec;                 /* decimated ring */
    uint32_t dec_size, dec_mask, dec_wr;
    int      dec_phase;           /* 0..3 */
    float    dec_lp;              /* one pole anti alias */
    uint32_t dec_since;           /* decimated samples since last analysis */
    float    period;              /* full rate samples, 0 = unknown */
    int      lag_min, lag_max;    /* in decimated samples */

    EngineState state;
    float    xfade;
    float    xfade_step;

    /* semitone ramp */
    float    semis_cur;
    float    semis_tgt;
    float    latched_dir;         /* +1 high, -1 low */
    float    range_hi_semis;      /* 12 or 24 */
    float    range_lo_semis;      /* 12 or 24 */
    float    range_semis;         /* the one in force, by direction */
    int      active_btn;          /* -1 = none, else 0..2 */

    /* times: last manipulated control wins */
    float    eff_rise_hi, eff_fall_hi;
    float    eff_rise_lo, eff_fall_lo;
    float    rise_prev, fall_prev, time_prev, rise_lo_prev, fall_lo_prev;
    int      times_valid;

    /* buttons */
    float    btn_prev[N_BTN];
    int      btn_edge[N_BTN];
    float    step_prev;
    int      step_prev_valid;
    float    selhi_prev, sello_prev;
    int      sel_prev_valid;
    int      sel_low;             /* UNI direction: 0 = High, 1 = Low */
    float    target_port_prev;
    int      target_port_valid;

    /* HMI */
    volatile const LV2_HMI_WidgetControl* hmi;
    volatile LV2_HMI_Addressing addr[P_COUNT];
    uint32_t caps[P_COUNT];       /* per-addressing capabilities */
    uint64_t now;
    float    tokens;
    uint64_t next_cache_forget;
    uint64_t next_ind_allowed;
    char     label_cache[P_COUNT][12];
    char     value_cache[P_COUNT][12];
    int      led_cache[N_LED];
    float    ind_sent;

    /* The drawn screen's three encoders. They are relative: after a turn the plugin asks the host
       to put the port back in the middle, and until the host has done it (or 0.4 s have gone) the
       value it reads there is its own request coming back, not a new turn. */
    const LV2_ControlInputPort_Change_Request* port_req;
    double   block_s;             /* this block, in seconds */
    int      scr_init;
    int      scr_field;           /* 0 DOWN octave, 1 DOWN times, 2 UP times, 3 UP octave */
    int      scr_side_seen;       /* the side armed when the field was last put on it */
    float    enc_last[3];
    float    enc_notch[3];        /* the smallest step seen on each: one notch */
    float    req_value[P_COUNT];  /* what was asked of the host, port by port */
    float    req_left[P_COUNT];   /* seconds the request still has to land */
    float    range_own[2];        /* an octave chosen on the screen (0 / 1), high then low ... */
    float    range_own_left[2];   /* ... in force until the port says the same, or this runs out */

    WhammyScreen scr;             /* the drawn screen */

    /* the second engine */
    Poly     poly;
    int      poly_ok;             /* its memory was there */
    int      engine;              /* the one in force: 0 Grain, 1 Poly. Changes only in bypass. */
} Whammy;

#include "whammy-screen.h"


/* ------------------------------------------------------- period tracker -- */

/* Normalised autocorrelation on a x4 decimated copy of the input.
   Cheap enough to run ~30 times a second: the lag range covers roughly
   75 Hz to 1200 Hz, which is the whole guitar range plus margin.
   Returns 0 when no convincing period is found (noise, silence, chord),
   in which case the caller keeps the previous window. */
static float track_period(Whammy* w)
{
    const int N = 384;                      /* analysis length, decimated */
    const int lo = w->lag_min, hi = w->lag_max;
    if ((int)w->dec_size < N + hi + 1) return 0.0f;

    const uint32_t base = w->dec_wr - (uint32_t)(N + hi);
    const float* d = w->dec;
    const uint32_t m = w->dec_mask;

    /* energy of the reference window */
    float e0 = 0.0f;
    for (int i = 0; i < N; ++i) {
        const float v = d[(base + (uint32_t)(hi + i)) & m];
        e0 += v * v;
    }
    if (e0 < 1e-6f) return 0.0f;            /* silence */

    float best = 0.0f;
    int best_lag = 0;
    for (int lag = lo; lag <= hi; ++lag) {
        float num = 0.0f, e1 = 0.0f;
        for (int i = 0; i < N; ++i) {
            const float a = d[(base + (uint32_t)(hi + i)) & m];
            const float b = d[(base + (uint32_t)(hi + i - lag)) & m];
            num += a * b;
            e1  += b * b;
        }
        if (e1 < 1e-9f) continue;
        /* normalised: immune to the note dying away */
        float r = num / (e0 > e1 ? e0 : e1);
        if (r > best) { best = r; best_lag = lag; }
    }

    if (best < 0.75f || best_lag == 0) return 0.0f;   /* not convincing */

    /* octave guard: prefer the shortest lag that is nearly as good, so a
       harmonic does not get mistaken for the fundamental */
    for (int lag = lo; lag < best_lag; ++lag) {
        if ((best_lag % lag) != 0 && (lag * 2 < best_lag)) continue;
        float num = 0.0f, e1 = 0.0f;
        for (int i = 0; i < N; ++i) {
            const float a = d[(base + (uint32_t)(hi + i)) & m];
            const float b = d[(base + (uint32_t)(hi + i - lag)) & m];
            num += a * b;
            e1  += b * b;
        }
        if (e1 < 1e-9f) continue;
        const float r = num / (e0 > e1 ? e0 : e1);
        if (r > best * 0.92f) { best_lag = lag; break; }
    }

    /* Refine at full rate around the coarse lag. The decimated search is
       only accurate to about 4 samples, and that error gets multiplied by
       k across the window - enough to put the two grains out of phase. */
    {
        const int c = best_lag * 4;
        const int lo2 = c - 6 > 8 ? c - 6 : 8;
        const int hi2 = c + 6;
        /* at least ~3 periods of the lowest note, or the refinement is
           reading less than one cycle and guesses */
        const int M = 2048;
        const uint32_t fbase = w->wr - (uint32_t)(M + hi2);
        const float* r = w->ring;
        const uint32_t fm = w->ring_mask;
        if (w->ring_size > (uint32_t)(M + hi2 + 8)) {
            float fe0 = 0.0f;
            for (int i = 0; i < M; ++i) {
                const float v = r[(fbase + (uint32_t)(hi2 + i)) & fm];
                fe0 += v * v;
            }
            if (fe0 > 1e-9f) {
                float fbest = -1.0f; int flag = c;
                for (int lag = lo2; lag <= hi2; ++lag) {
                    float num = 0.0f, e1 = 0.0f;
                    for (int i = 0; i < M; ++i) {
                        const float a = r[(fbase + (uint32_t)(hi2 + i)) & fm];
                        const float b = r[(fbase + (uint32_t)(hi2 + i - lag)) & fm];
                        num += a * b;
                        e1  += b * b;
                    }
                    if (e1 < 1e-12f) continue;
                    const float rr = num / (fe0 > e1 ? fe0 : e1);
                    if (rr > fbest) { fbest = rr; flag = lag; }
                }
                if (fbest > 0.75f) {
                    /* parabolic interpolation on the correlation peak:
                       the true period is rarely a whole sample, and the
                       rounding error gets multiplied by k across the
                       window */
                    if (flag > lo2 && flag < hi2) {
                        float y[3];
                        for (int j = -1; j <= 1; ++j) {
                            const int lag = flag + j;
                            float num = 0.0f, e1 = 0.0f;
                            for (int i = 0; i < M; ++i) {
                                const float a = r[(fbase + (uint32_t)(hi2 + i)) & fm];
                                const float b = r[(fbase + (uint32_t)(hi2 + i - lag)) & fm];
                                num += a * b;
                                e1  += b * b;
                            }
                            y[j + 1] = e1 > 1e-12f ? num / (fe0 > e1 ? fe0 : e1) : 0.0f;
                        }
                        const float den = y[0] - 2.0f * y[1] + y[2];
                        if (f_abs(den) > 1e-9f) {
                            float dl = 0.5f * (y[0] - y[2]) / den;
                            if (dl > -1.0f && dl < 1.0f)
                                return (float)flag + dl;
                        }
                    }
                    return (float)flag;
                }
            }
        }
    }

    return (float)best_lag * 4.0f;          /* back to full rate */
}

/* Grain window = an EVEN number of periods. Even matters: the two grains
   sit half a window apart, so an even count puts that half-window on an
   exact whole number of periods and the pair splices in phase. That is
   what kills the warble. */
static void update_window(Whammy* w)
{
    if (w->period <= 1.0f) return;
    /* ceiling, not truncation: a truncated k lands BELOW win_min and the
       window then gets rejected, leaving the engine unsynced */
    int k = (int)(w->win_min / w->period);
    if ((float)k * w->period < w->win_min) ++k;
    if (k < 2) k = 2;
    if (k & 1) ++k;
    float want = (float)k * w->period;
    while (want > w->win_max && k > 2) { k -= 2; want = (float)k * w->period; }
    if (want < w->win_min || want > w->win_max) return;
    /* ignore jitter: only a real note change is worth a new window */
    if (f_abs(want - w->win) < w->win * 0.02f) { w->win_pending = 0.0f; return; }
    w->win_pending = want;
}

/* ------------------------------------------------------------------- HMI -- */

/* global screen budget: the serial link saturates fast (2006 msg/s
   measured once on the looper). One token = one message; what is not
   sent stays pending and goes out later. */
static int budget_take(Whammy* w)
{
    if (w->tokens >= 1.0f) { w->tokens -= 1.0f; return 1; }
    return 0;
}

static void hmi_label(Whammy* w, int port, const char* text)
{
    const LV2_HMI_WidgetControl* h = (const LV2_HMI_WidgetControl*)w->hmi;
    LV2_HMI_Addressing a = w->addr[port];
    if (!h || !a) return;
    if (!(w->caps[port] & LV2_HMI_AddressingCapability_Label)) return;
    if (strncmp(w->label_cache[port], text, sizeof w->label_cache[port]) == 0)
        return;
    if (!budget_take(w)) return;   /* cache untouched -> retried next pass */
    strncpy(w->label_cache[port], text, sizeof w->label_cache[port] - 1);
    w->label_cache[port][sizeof w->label_cache[port] - 1] = '\0';
    h->set_label(h->handle, a, text);
}

/* second footswitch line (the one drawing ON/OFF by default) */
static void hmi_value(Whammy* w, int port, const char* text)
{
    const LV2_HMI_WidgetControl* h = (const LV2_HMI_WidgetControl*)w->hmi;
    LV2_HMI_Addressing a = w->addr[port];
    if (!h || !a) return;
    if (!(w->caps[port] & LV2_HMI_AddressingCapability_Value)) return;
    if (strncmp(w->value_cache[port], text, sizeof w->value_cache[port]) == 0)
        return;
    if (!budget_take(w)) return;   /* cache untouched -> retried next pass */
    strncpy(w->value_cache[port], text, sizeof w->value_cache[port] - 1);
    w->value_cache[port][sizeof w->value_cache[port] - 1] = '\0';
    h->set_value(h->handle, a, text);
}

static void hmi_led(Whammy* w, int slot, LV2_HMI_LED_Colour c)
{
    const LV2_HMI_WidgetControl* h = (const LV2_HMI_WidgetControl*)w->hmi;
    const int port = led_port[slot];
    LV2_HMI_Addressing a = w->addr[port];
    const int edge = slot < N_BTN ? w->btn_edge[slot] : 0;
    if (!h || !a || !(w->caps[port] & LV2_HMI_AddressingCapability_LED)) {
        if (slot < N_BTN) w->btn_edge[slot] = 0;
        return;
    }
    /* one write per switch per pass: send only on change or fresh edge
       (firmware repaints LEDs on every press) */
    if (w->led_cache[slot] == (int)c && !edge) return;
    if (!budget_take(w)) return;   /* edge stays pending until sent */
    w->led_cache[slot] = (int)c;
    if (slot < N_BTN) w->btn_edge[slot] = 0;
    h->set_led_with_blink(h->handle, a, c, 0, 0);
}

/* Switch label bar, per direction (each button knows its own direction,
 * so it can use the clearer one-way reading):
 *   high: starts empty -------  and fills   =======
 *   low : starts full  =======  and empties -------
 * mag is the travelled fraction, 0..1. */
static void make_bar(char out[8], float mag, float dir)
{
    if (mag < 0.0f) mag = 0.0f;
    if (mag > 1.0f) mag = 1.0f;
    int cells = (int)(mag * 7.0f + 0.5f);
    if (dir < 0.0f) cells = 7 - cells;      /* low: full at rest */
    if (cells < 0) cells = 0;
    if (cells > 7) cells = 7;
    for (int i = 0; i < 7; ++i)
        out[i] = i < cells ? '=' : '-';
    out[7] = '\0';
}

static void hmi_pass(Whammy* w)
{
    if (!w->hmi) return;

    /* forget label/value caches once per second so page changes repaint
       us (LEDs keep their cache: no blink phase to restart) */
    if (w->now >= w->next_cache_forget) {
        w->next_cache_forget = w->now + (uint64_t)w->sr;
        memset(w->label_cache, 0, sizeof w->label_cache);
        memset(w->value_cache, 0, sizeof w->value_cache);
        w->ind_sent = -2.0f;
    }

    const float span = w->range_semis >= 1.0f ? w->range_semis : 12.0f;
    const float snorm = clampf(w->semis_cur / span, -1.0f, 1.0f);
    const int moving = f_abs(w->semis_cur) > 0.001f;
    const int act = (moving && w->active_btn >= 0) ? w->active_btn : -1;

    /* rest bars per direction; UNI follows the armed direction */
    char bar_hi[8], bar_lo[8], bar_act[8];
    make_bar(bar_hi, 0.0f, +1.0f);           /* ------- */
    make_bar(bar_lo, 0.0f, -1.0f);           /* ======= */
    make_bar(bar_act, f_abs(snorm), w->latched_dir);

    /* Priority order on the screen budget: the bar under the foot,
       its LED, the shared encoder bar, then the idle widgets. */
    if (act >= 0) {
        hmi_label(w, btn_port[act], bar_act);     /* the animation HE sees */
        hmi_value(w, btn_port[act], w->latched_dir > 0.0f ? "HIGH" : "LOW");
        hmi_led(w, act, (w->latched_dir > 0.0f) ? LV2_HMI_LED_Colour_Red
                                                : LV2_HMI_LED_Colour_Blue);
    }

    /* the shared bar comes next (convention B: rest at mid) */
    {
        const LV2_HMI_WidgetControl* h = (const LV2_HMI_WidgetControl*)w->hmi;
        LV2_HMI_Addressing a = w->addr[P_PROGRESS];
        if (h && a && (w->caps[P_PROGRESS] & LV2_HMI_AddressingCapability_Indicator)) {
            const float ind = 0.5f + snorm * 0.5f;
            const int due = w->now >= w->next_ind_allowed;
            if (due && f_abs(ind - w->ind_sent) > 0.01f && budget_take(w)) {
                w->ind_sent = ind;
                w->next_ind_allowed = w->now + (uint64_t)(w->sr / 12.0);
                h->set_indicator(h->handle, a, ind);
            }
        }
    }

    /* idle widgets last: name back at rest, value = rest bar */
    for (int b = 0; b < N_BTN; ++b) {
        if (b == act) continue;
        hmi_label(w, btn_port[b], btn_rest_label[b]);
        hmi_led(w, b, LV2_HMI_LED_Colour_Off);
        float d = btn_dir[b];
        if (d == 0.0f) d = w->sel_low ? -1.0f : 1.0f;
        hmi_value(w, btn_port[b], d > 0.0f ? bar_hi : bar_lo);
    }

    /* selectors: name fixed, value marks the armed one, LED colour too */
    hmi_label(w, P_SEL_HI, "SEL HI");
    hmi_label(w, P_SEL_LO, "SEL LO");
    hmi_value(w, P_SEL_HI, w->sel_low ? "-" : "ARMED");
    hmi_value(w, P_SEL_LO, w->sel_low ? "ARMED" : "-");
    hmi_led(w, N_BTN + 0, w->sel_low ? LV2_HMI_LED_Colour_Off : LV2_HMI_LED_Colour_Red);
    hmi_led(w, N_BTN + 1, w->sel_low ? LV2_HMI_LED_Colour_Blue : LV2_HMI_LED_Colour_Off);

    hmi_label(w, P_STEP_TGT, "TARGET");
    hmi_value(w, P_STEP_TGT, w->sel_low ? "LOW" : "HIGH");
    hmi_label(w, P_PROGRESS, "WHAMMY");
}

/* --------------------------------------------------------------- controls -- */

/* ask the host to set one of our own input ports; noted, so that its echo is not taken for a gesture */
static void ask_port(Whammy* w, int port, float value)
{
    if (!w->port_req || port >= P_COUNT) return;
    w->req_value[port] = value;
    w->req_left[port] = 0.4f;
    w->port_req->request_change(w->port_req->handle, (uint32_t)port, value);
}

static const int   scr_port[3]   = { P_SCR_SIDE, P_SCR_GO, P_SCR_BACK };
static const float scr_centre[3] = { 0.5f, 1500.0f, 1500.0f };

/* one notch on a time: 5 ms steps under 300, 10 under a second, 25 above */
static float time_stepped(float v, int notches, int up)
{
    while (notches-- > 0) {
        if (up) {
            v += v < 300.0f ? 5.0f : v < 1000.0f ? 10.0f : 25.0f;
            if (v > 3000.0f) { v = 3000.0f; break; }
        } else {
            const float at = v - 0.5f;
            v -= at < 300.0f ? 5.0f : at < 1000.0f ? 10.0f : 25.0f;
            if (v < 0.0f) { v = 0.0f; break; }
        }
    }
    return (float)(int)(v / 5.0f + 0.5f) * 5.0f;
}

/* the three encoders of the drawn screen */
static void screen_encoders(Whammy* w)
{
    const float dt = (float)w->block_s;
    for (int i = 0; i < P_COUNT; ++i)
        if (w->req_left[i] > 0.0f) {
            w->req_left[i] -= dt;
            if (w->req_left[i] <= 0.0f) {         /* the host never answered: take the port as it is */
                w->req_left[i] = 0.0f;
                for (int k = 0; k < 3; ++k) if (i == scr_port[k]) w->enc_last[k] = *w->port[i];
            }
        }
    if (!w->scr_init) {
        w->scr_init = 1;
        w->scr_field = w->sel_low ? 1 : 2;
        w->scr_side_seen = w->sel_low;
        for (int k = 0; k < 3; ++k) {
            const float v = *w->port[scr_port[k]];
            w->enc_last[k] = v;
            if (f_abs(v - scr_centre[k]) > 0.001f) ask_port(w, scr_port[k], scr_centre[k]);
        }
    }
    if (w->scr_side_seen != w->sel_low) {          /* armed from elsewhere: the field follows */
        w->scr_side_seen = w->sel_low;
        w->scr_field = w->sel_low ? 1 : 2;
    }
    for (int k = 0; k < 3; ++k) {
        const int port = scr_port[k];
        const float v = *w->port[port];
        float d, a;
        int n = 1;
        if (w->req_left[port] > 0.0f && f_abs(v - w->req_value[port]) < 0.0001f) {
            w->req_left[port] = 0.0f;              /* our own request has landed */
            w->enc_last[k] = v;
            continue;
        }
        if (v == w->enc_last[k]) continue;
        d = v - w->enc_last[k];
        w->enc_last[k] = v;
        a = f_abs(d);
        if (a > 0.000001f && (w->enc_notch[k] <= 0.0f || a < w->enc_notch[k])) w->enc_notch[k] = a;
        if (w->enc_notch[k] > 0.0f) {
            n = (int)(a / w->enc_notch[k] + 0.5f);
            if (n <= 0) n = 1;
            if (n > 8) n = 8;
        }
        if (k == 0) {                              /* encoder 1 walks the fields; the side follows */
            int f = w->scr_field + (d > 0.0f ? n : -n);
            if (f > 3) f = 3;
            if (f < 0) f = 0;
            w->sel_low = f <= 1;
            w->scr_field = f;
            w->scr_side_seen = w->sel_low;
        } else if (w->scr_field == 1 || w->scr_field == 2) {   /* a times field: 2 = go, 3 = back */
            const int hi = w->scr_field == 2;
            float* t = hi ? (k == 2 ? &w->eff_fall_hi : &w->eff_rise_hi)
                          : (k == 2 ? &w->eff_fall_lo : &w->eff_rise_lo);
            *t = time_stepped(*t, n, d > 0.0f);
            ask_port(w, hi ? (k == 2 ? P_FALL_MS : P_RISE_MS) : (k == 2 ? P_FALL_LO : P_RISE_LO), *t);
        } else if (k == 1) {                       /* an octave field: encoder 2 flips 1 <-> 2 octaves */
            const int lo = w->scr_field == 0;
            float* semis = lo ? &w->range_lo_semis : &w->range_hi_semis;
            const float two = *semis > 12.5f ? 0.0f : 1.0f;
            *semis = two > 0.5f ? 24.0f : 12.0f;
            w->range_own[lo] = two;
            w->range_own_left[lo] = 0.6f;
            ask_port(w, lo ? P_RANGE_LO : P_RANGE, two);
        }
        if (f_abs(v - scr_centre[k]) > 0.001f) ask_port(w, port, scr_centre[k]);
    }
}

static void control_pass(Whammy* w)
{
    /* TARGET encoder port: adopt only genuine changes (the host may
       resend the same value; reacting to absolute values reimposed
       stale choices on the looper) */
    const float tp = *w->port[P_TARGET];
    if (!w->target_port_valid) {
        w->target_port_prev = tp;
        w->target_port_valid = 1;
        w->sel_low = tp > 0.5f;
    } else if (tp != w->target_port_prev) {
        w->target_port_prev = tp;
        w->sel_low = tp > 0.5f;
    }

    /* STEP TGT: any value change flips (works for foot toggle and
       encoder click alike - a click has no release) */
    const float sp = *w->port[P_STEP_TGT];
    if (!w->step_prev_valid) {
        w->step_prev = sp;
        w->step_prev_valid = 1;
    } else if (sp != w->step_prev) {
        w->step_prev = sp;
        w->sel_low = !w->sel_low;
    }

    /* times: RISE and FALL each own their side, TIME sets both;
       whichever moved last has the last word */
    const float rp  = clampf(*w->port[P_RISE_MS], 0.0f, 3000.0f);
    const float fp  = clampf(*w->port[P_FALL_MS], 0.0f, 3000.0f);
    const float rlp = clampf(*w->port[P_RISE_LO], 0.0f, 3000.0f);
    const float flp = clampf(*w->port[P_FALL_LO], 0.0f, 3000.0f);
    const float gp  = clampf(*w->port[P_TIME_MS], 0.0f, 3000.0f);
    if (!w->times_valid) {
        w->times_valid = 1;
        w->rise_prev = rp; w->fall_prev = fp;
        w->rise_lo_prev = rlp; w->fall_lo_prev = flp; w->time_prev = gp;
        w->eff_rise_hi = rp;  w->eff_fall_hi = fp;
        w->eff_rise_lo = rlp; w->eff_fall_lo = flp;
    } else {
        if (rp  != w->rise_prev)    { w->rise_prev = rp;     w->eff_rise_hi = rp; }
        if (fp  != w->fall_prev)    { w->fall_prev = fp;     w->eff_fall_hi = fp; }
        if (rlp != w->rise_lo_prev) { w->rise_lo_prev = rlp; w->eff_rise_lo = rlp; }
        if (flp != w->fall_lo_prev) { w->fall_lo_prev = flp; w->eff_fall_lo = flp; }
        if (gp  != w->time_prev)    { w->time_prev = gp;
            w->eff_rise_hi = gp; w->eff_fall_hi = gp;
            w->eff_rise_lo = gp; w->eff_fall_lo = gp; }
    }

    /* direct selectors: any change arms its side, idempotent by design
       (a foot press without momentary = one change; with momentary = two
       changes, both saying the same thing; an encoder click = one) */
    {
        const float shi = *w->port[P_SEL_HI];
        const float slo = *w->port[P_SEL_LO];
        if (!w->sel_prev_valid) {
            w->selhi_prev = shi; w->sello_prev = slo; w->sel_prev_valid = 1;
        } else {
            if (shi != w->selhi_prev) { w->selhi_prev = shi; w->sel_low = 0; }
            if (slo != w->sello_prev) { w->sello_prev = slo; w->sel_low = 1; }
        }
    }

    /* range: 1 or 2 octaves, chosen per direction */
    /* (an octave just chosen on the screen holds until its port says the same) */
    for (int lo = 0; lo < 2; ++lo) {
        float two = (*w->port[lo ? P_RANGE_LO : P_RANGE] > 0.5f) ? 1.0f : 0.0f;
        if (w->range_own_left[lo] > 0.0f) {
            w->range_own_left[lo] -= (float)w->block_s;
            if (w->range_own[lo] == two) w->range_own_left[lo] = 0.0f;
            else two = w->range_own[lo];
        }
        *(lo ? &w->range_lo_semis : &w->range_hi_semis) = two > 0.5f ? 24.0f : 12.0f;
    }

    screen_encoders(w);

    /* Buttons. Engagement is driven by PRESS EDGES only, never by the
       level. If the machine drops a release message the port stays at 1
       for ever; with level-driven engagement that button kept the engine
       hostage and every other switch became dead (reported from the
       stage: the low bend stuck on, LED stuck blue). Edge-driven, the
       next press elsewhere simply takes over, and the stale port is
       cleared by its own next release. */
    int pressed[N_BTN], went_down[N_BTN];
    for (int b = 0; b < N_BTN; ++b) {
        const float v = *w->port[btn_port[b]];
        pressed[b] = v > 0.5f;
        const int was = w->btn_prev[b] > 0.5f;
        went_down[b] = (pressed[b] && !was);
        if (pressed[b] != was) w->btn_edge[b] = 1;
        w->btn_prev[b] = v;
    }

    /* a release of the button that holds the engine always frees it */
    if (w->active_btn >= 0 && !pressed[w->active_btn])
        w->active_btn = -1;

    /* a fresh press takes the engine, whatever was going on before */
    for (int b = 0; b < N_BTN; ++b)
        if (went_down[b]) { w->active_btn = b; break; }

    if (w->active_btn >= 0) {
        float dir = btn_dir[w->active_btn];
        if (dir == 0.0f) dir = w->sel_low ? -1.0f : 1.0f;    /* UNI */
        w->range_semis = dir < 0.0f ? w->range_lo_semis : w->range_hi_semis;
        w->semis_tgt   = dir * w->range_semis;
        w->latched_dir = dir;
    } else {
        w->semis_tgt = 0.0f;
        /* latched_dir stays: the fall uses it for the bar */
    }
}

/* ------------------------------------------------------------------ audio -- */

static void run(LV2_Handle instance, uint32_t n)
{
    Whammy* w = (Whammy*)instance;
    const float* in = w->in;
    float* out = w->out;
    if (!in || !out) return;

    w->block_s = (double)n / w->sr;
    control_pass(w);

    /* per sample semitone steps; < 1 ms means instant (also guards /0) */
    const float span = w->range_semis >= 1.0f ? w->range_semis : 12.0f;
    /* which side's timing applies is decided by the direction we are on */
    const float t_rise = w->latched_dir < 0.0f ? w->eff_rise_lo : w->eff_rise_hi;
    const float t_fall = w->latched_dir < 0.0f ? w->eff_fall_lo : w->eff_fall_hi;
    const float step_rise = (t_rise < 1.0f)
        ? 1e9f : span / (t_rise * 0.001f * (float)w->sr);
    const float step_fall = (t_fall < 1.0f)
        ? 1e9f : span / (t_fall * 0.001f * (float)w->sr);

    const float dryk = clampf(*w->port[P_DRY], 0.0f, 100.0f) * 0.01f;
    const uint32_t mask = w->ring_mask;
    float* ring = w->ring;

    /* the engine is chosen when no bend is on; POLY starts from an empty ring */
    if (w->state == ST_BYPASS) {
        const int want = w->poly_ok && *w->port[P_ENGINE] > 0.5f;
        if (want && !w->engine) pl_reset(&w->poly);
        w->engine = want;
    }

    /* decimate by 4 for the tracker (one pole anti alias first) */
    for (uint32_t i = 0; i < n; ++i) {
        w->dec_lp += 0.35f * (in[i] - w->dec_lp);
        if (++w->dec_phase >= 4) {
            w->dec_phase = 0;
            w->dec[w->dec_wr & w->dec_mask] = w->dec_lp;
            ++w->dec_wr;
            ++w->dec_since;
        }
    }
    /* analyse ~30 times a second (every 400 decimated samples at 48k) */
    if (w->dec_since >= (uint32_t)(w->sr / 4.0 / 30.0)) {
        w->dec_since = 0;
        const float p = track_period(w);
        if (p > 1.0f) {
            /* light smoothing, but jump straight to a clearly new note */
            if (w->period <= 1.0f || f_abs(p - w->period) > w->period * 0.15f)
                w->period = p;
            else
                w->period += 0.35f * (p - w->period);
            update_window(w);
        }
    }

    for (uint32_t i = 0; i < n; ++i) {
        const float x = in[i];

        /* the ring is always fed, so an engage always has real history */
        ring[w->wr & mask] = x;

        /* ramp, linear in semitones */
        const float d = w->semis_tgt - w->semis_cur;
        if (d != 0.0f) {
            const float step = (f_abs(w->semis_tgt) > f_abs(w->semis_cur))
                             ? step_rise : step_fall;
            if (f_abs(d) <= step) w->semis_cur = w->semis_tgt;
            else w->semis_cur += d > 0.0f ? step : -step;
        }

        /* engine state */
        if (w->state == ST_BYPASS) {
            /* the only safe place to resize the grain window */
            if (w->win_pending > 0.0f) {
                w->win = w->win_pending;
                w->inv_win = 1.0f / w->win;
                w->win_pending = 0.0f;
            }
            if (w->semis_tgt != 0.0f || w->semis_cur != 0.0f) {
                w->state = ST_FADE_IN;
                w->xfade = 0.0f;
                w->phi   = 0.0f;      /* restart grains cleanly */
                if (w->engine) {      /* POLY: the tap starts at the floor, nothing planned */
                    Poly* p = &w->poly;
                    p->fading = 0;
                    p->ra = p->rb = (double)(p->written - p->d_min);
                    p->search.active = p->search.ready = 0;
                }
            }
        }

        float y;
        if (w->engine) {
            /* POLY. Its ring and its attack detector are fed even in bypass. */
            Poly* p = &w->poly;
            float mixed = x;
            if (w->state != ST_BYPASS) {
                const double ratio = (double)fast_exp2(w->semis_cur * (1.0f / 12.0f));
                if (ratio != p->ratio) {
                    /* a pending search was planned for the old drift: a small change the same way
                       keeps it, a change of direction or a big jump starts over */
                    const int was = p->ratio > 1.0 ? 1 : p->ratio < 1.0 ? -1 : 0;
                    const int is = ratio > 1.0 ? 1 : ratio < 1.0 ? -1 : 0;
                    const double by = ratio > p->ratio ? ratio - p->ratio : p->ratio - ratio;
                    if (was != is || by > 0.1) p->search.active = p->search.ready = 0;
                    p->ratio = ratio;
                    pl_fade_range(p);
                }
            }
            {
                const int onset = pl_feed(p, x);
                if (w->state != ST_BYPASS) mixed = pl_shift(p, onset, dryk);
            }
            if (w->state == ST_BYPASS) {
                y = x;
            } else if (w->state == ST_FADE_IN) {
                w->xfade += w->xfade_step;
                if (w->xfade >= 1.0f) { w->xfade = 1.0f; w->state = ST_ACTIVE; }
                const float a = sstep(w->xfade);
                y = x * (1.0f - a) + mixed * a;
            } else if (w->state == ST_FADE_OUT) {
                w->xfade -= w->xfade_step;
                if (w->xfade <= 0.0f) {
                    w->xfade = 0.0f;
                    w->state = ST_BYPASS;
                    y = x;
                    if (p->ratio != 1.0) { p->ratio = 1.0; pl_fade_range(p); }
                } else {
                    const float a = sstep(w->xfade);
                    y = x * (1.0f - a) + mixed * a;
                }
            } else {
                if (w->semis_cur == 0.0f && w->semis_tgt == 0.0f) w->state = ST_FADE_OUT;
                y = mixed;
            }
        } else if (w->state == ST_BYPASS) {
            y = x;                    /* out == in, sample for sample */
        } else {
            /* granular tap pair on the ring */
            const float ratio = fast_exp2(w->semis_cur * (1.0f / 12.0f));
            const float prev_phi = w->phi;
            w->phi += (1.0f - ratio) * w->inv_win;
            w->phi -= (float)(int)w->phi;
            if (w->phi < 0.0f) w->phi += 1.0f;

            /* The window is NEVER changed while the engine is running.
               There is no quiet moment to do it in: the two grains are
               half a window apart, so when one is at its quietest the
               other is at its loudest, and moving its read pointer
               clicks. That was the crack heard at the top of a held
               bend, where the tracker kept nudging the window. The
               pending value is taken up in bypass instead. */
            const float win = w->win;
            (void)prev_phi;

            float ph2 = w->phi + 0.5f;
            if (ph2 >= 1.0f) ph2 -= 1.0f;

            float wet = 0.0f;
            const float ph[2] = { w->phi, ph2 };
            for (int t = 0; t < 2; ++t) {
                const float delay = ph[t] * win + 1.0f;
                const float pos = (float)w->wr - delay;
                const int32_t ip = (int32_t)pos - (pos < (float)(int32_t)pos ? 1 : 0);
                const float fr = pos - (float)ip;
                const float s0 = ring[(uint32_t)ip & mask];
                const float s1 = ring[((uint32_t)ip + 1u) & mask];
                const float tri = 1.0f - f_abs(2.0f * ph[t] - 1.0f);
                wet += (s0 + fr * (s1 - s0)) * sstep(tri);
            }

            const float mixed = wet * (1.0f - dryk) + x * dryk;

            if (w->state == ST_FADE_IN) {
                w->xfade += w->xfade_step;
                if (w->xfade >= 1.0f) { w->xfade = 1.0f; w->state = ST_ACTIVE; }
                const float a = sstep(w->xfade);
                y = x * (1.0f - a) + mixed * a;
            } else if (w->state == ST_FADE_OUT) {
                w->xfade -= w->xfade_step;
                if (w->xfade <= 0.0f) {
                    w->xfade = 0.0f;
                    w->state = ST_BYPASS;
                    y = x;
                } else {
                    const float a = sstep(w->xfade);
                    y = x * (1.0f - a) + mixed * a;
                }
            } else { /* ACTIVE */
                if (w->semis_cur == 0.0f && w->semis_tgt == 0.0f)
                    w->state = ST_FADE_OUT;
                y = mixed;
            }
        }

        out[i] = y;
        ++w->wr;
    }

    /* live position for the web icon, -1 .. +1 */
    {
        const float sp = w->range_semis >= 1.0f ? w->range_semis : 12.0f;
        if (w->pos_out) *w->pos_out = clampf(w->semis_cur / sp, -1.0f, 1.0f);
    }

    w->now += n;
    w->tokens += (float)n * (SCREEN_RATE / (float)w->sr);
    if (w->tokens > SCREEN_BURST) w->tokens = SCREEN_BURST;
    hmi_pass(w);
    ws_name_ports(&w->scr, w);
    ws_tick_screen(&w->scr, w, w->block_s);
}

/* -------------------------------------------------------------- lifecycle -- */

/* what a port nobody connected reads */
static const float neutral_cell = 0.0f;

static LV2_Handle instantiate(const LV2_Descriptor* d, double sr,
                              const char* bundle, const LV2_Feature* const* f)
{
    (void)d; (void)bundle;
    Whammy* w = (Whammy*)calloc(1, sizeof(Whammy));
    if (!w) return NULL;

    w->sr = sr > 1000.0 ? sr : 48000.0;
    w->win_min = (float)(w->sr * 0.030);          /* 30 ms floor */
    w->win_max = (float)(w->sr * 0.090);          /* 90 ms ceiling */
    w->win = (float)(w->sr * 0.045);              /* until a period is known */
    w->inv_win = 1.0f / w->win;
    w->win_pending = 0.0f;
    w->range_semis = 12.0f;
    w->range_hi_semis = 12.0f;
    w->range_lo_semis = 12.0f;

    uint32_t need = (uint32_t)(w->win_max) + 64u;
    uint32_t size = 1024u;
    while (size < need * 2u && size < (1u << 20)) size <<= 1;
    w->ring_size = size;
    w->ring_mask = size - 1u;
    w->ring = (float*)calloc(size, sizeof(float));
    if (!w->ring) { free(w); return NULL; }

    /* decimated ring for the tracker: analysis window + longest lag */
    {
        const double dsr = w->sr / 4.0;
        w->lag_min = (int)(dsr / 1200.0);         /* ~1200 Hz */
        w->lag_max = (int)(dsr / 75.0);           /* ~75 Hz */
        if (w->lag_min < 2) w->lag_min = 2;
        uint32_t dneed = (uint32_t)(384 + w->lag_max + 8);
        uint32_t dsize = 256u;
        while (dsize < dneed * 2u && dsize < (1u << 16)) dsize <<= 1;
        w->dec_size = dsize;
        w->dec_mask = dsize - 1u;
        w->dec = (float*)calloc(dsize, sizeof(float));
        if (!w->dec) { free(w->ring); free(w); return NULL; }
    }
    w->poly_ok = pl_init(&w->poly, w->sr);
    for (int i = 0; i < P_COUNT; ++i) w->port[i] = &neutral_cell;   /* until the host connects them */

    w->xfade_step = 1.0f / (float)(w->sr * 0.006); /* 6 ms fades */
    w->active_btn = -1;
    w->latched_dir = 1.0f;
    w->eff_rise_hi = 300.0f; w->eff_fall_hi = 300.0f;
    w->eff_rise_lo = 300.0f; w->eff_fall_lo = 300.0f;
    w->ind_sent = -2.0f;
    for (int l = 0; l < N_LED; ++l) w->led_cache[l] = -1;

    for (int i = 0; f && f[i]; ++i)
        if (strcmp(f[i]->URI, LV2_HMI__WidgetControl) == 0)
            w->hmi = (const LV2_HMI_WidgetControl*)f[i]->data;
        else if (strcmp(f[i]->URI, LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI) == 0)
            w->port_req = (const LV2_ControlInputPort_Change_Request*)f[i]->data;
        else if (strcmp(f[i]->URI, ALABS_HMI__WidgetDraw) == 0 && f[i]->data) {
            const ALABS_HMI_WidgetDraw* wd = (const ALABS_HMI_WidgetDraw*)f[i]->data;
            if (wd->size >= ALABS_HMI_WIDGETDRAW_SIZE_BASE && wd->draw_bitmap) w->scr.draw = wd;
        }

    return (LV2_Handle)w;
}

static void connect_port(LV2_Handle h, uint32_t port, void* data)
{
    Whammy* w = (Whammy*)h;
    if (port == P_IN)  { w->in  = (const float*)data; return; }
    if (port == P_OUT) { w->out = (float*)data; return; }
    if (port == P_POSITION) {
        /* never route an OUTPUT to the shared neutral cell: it is const,
           and every unconnected port shares it */
        w->pos_out = (float*)data;
        w->port[port] = data ? (const float*)data : &neutral_cell;
        return;
    }
    if (port < P_COUNT)
        /* unconnected ports point at a neutral cell, never at NULL */
        w->port[port] = data ? (const float*)data : &neutral_cell;
}

static void activate(LV2_Handle h)
{
    Whammy* w = (Whammy*)h;
    memset(w->ring, 0, w->ring_size * sizeof(float));
    w->wr = 0;
    w->phi = 0.0f;
    memset(w->dec, 0, w->dec_size * sizeof(float));
    w->dec_wr = 0; w->dec_phase = 0; w->dec_lp = 0.0f; w->dec_since = 0;
    w->period = 0.0f;
    w->win = (float)(w->sr * 0.045);
    w->inv_win = 1.0f / w->win;
    w->win_pending = 0.0f;
    w->semis_cur = w->semis_tgt = 0.0f;
    w->state = ST_BYPASS;
    w->xfade = 0.0f;
    w->active_btn = -1;
    w->step_prev_valid = 0;
    w->target_port_valid = 0;
    w->sel_prev_valid = 0;
    w->times_valid = 0;
    memset(w->label_cache, 0, sizeof w->label_cache);
    memset(w->value_cache, 0, sizeof w->value_cache);
    for (int b = 0; b < N_BTN; ++b) w->btn_edge[b] = 0;
    for (int l = 0; l < N_LED; ++l) w->led_cache[l] = -1;
    w->ind_sent = -2.0f;
    w->tokens = SCREEN_BURST;
    if (w->poly_ok) pl_reset(&w->poly);
    w->engine = 0;
    w->scr_init = 0;
    memset(w->req_left, 0, sizeof w->req_left);
    w->range_own_left[0] = w->range_own_left[1] = 0.0f;
}

static void cleanup(LV2_Handle h)
{
    Whammy* w = (Whammy*)h;
    free(w->ring);
    free(w->dec);
    if (w->poly_ok) { free(w->poly.buf); free(w->poly.ref); }
    free(w);
}

/* ------------------------------------------------------- HMI notification -- */

static void hmi_addressed(LV2_Handle h, uint32_t index,
                          LV2_HMI_Addressing a, const LV2_HMI_AddressingInfo* info)
{
    (void)info;
    Whammy* w = (Whammy*)h;
    if (index < P_COUNT) {
        w->addr[index] = a;
        w->caps[index] = info ? (uint32_t)info->caps : 0u;
        w->label_cache[index][0] = '\0';
        w->value_cache[index][0] = '\0';
        for (int l = 0; l < N_LED; ++l)
            if (led_port[l] == (int)index) w->led_cache[l] = -1;
        if (index == P_PROGRESS) w->ind_sent = -2.0f;
        w->tokens = SCREEN_BURST;   /* a new page must paint now */
    }
}

static void hmi_unaddressed(LV2_Handle h, uint32_t index)
{
    Whammy* w = (Whammy*)h;
    if (index < P_COUNT) w->addr[index] = NULL;
}

static const LV2_HMI_PluginNotification hmi_notif = {
    hmi_addressed,
    hmi_unaddressed,
};

static void widget_shown(LV2_Handle h, const char* symbol, ALABS_HMI_Widget widget, const ALABS_HMI_WidgetArea* area)
{
    Whammy* w = (Whammy*)h;
    if (symbol && strcmp(symbol, WS_SYMBOL) == 0) ws_shown(&w->scr, widget, area);
}
static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget widget) { ws_hidden(&((Whammy*)h)->scr, widget); }
static const ALABS_HMI_WidgetNotification widget_notif = { sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden };

static const void* extension_data(const char* uri)
{
    if (strcmp(uri, LV2_HMI__PluginNotification) == 0)
        return &hmi_notif;
    if (strcmp(uri, ALABS_HMI__WidgetNotification) == 0)
        return &widget_notif;
    return NULL;
}

static const LV2_Descriptor descriptor = {
    PLUGIN_URI,
    instantiate,
    connect_port,
    activate,
    run,
    NULL,
    cleanup,
    extension_data,
};

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t index)
{
    return index == 0 ? &descriptor : NULL;
}

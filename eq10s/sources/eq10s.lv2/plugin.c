/*
 * eq10s -- ten band equaliser for the MOD Dwarf, with its own screen.
 *
 * BUILD34 (found again from the binary installed on the Dwarf, 2026-12-23; this source is BUILD35, the
 * same thing made editable): everything in English; a second widget, "screen", draws the whole display
 * to the common charter (eq-screen.h) and Curve stays for the pedalboards that have it; switch 1 comes
 * in three lengths (click: input 1 <-> 2; let go while STORE fills: store; kept down two seconds: the
 * memories, walked at the foot - SW 1 next / previous, SW 2 GO); renaming ends on OK or CANCEL past the
 * eighth letter; fact_1 / fact_2 give an input a factory curve from the web page; the page's name
 * (pn_show, pn1_*) comes up on a tab. The gestures below are those of BUILD26, kept where not said
 * otherwise here.
 *
 * BUILD26: the plugin owns the whole machine. Five control ports are named
 * after the hardware, not after what they set, and the navigation is built
 * inside the plugin:
 *
 *   ENC 1   the ring: ten bands, then VOLUME, PRESET, MEMOIRE, LINK (wraps)
 *   ENC 2   on a band: gain        on a page: the page's value
 *   ENC 3   on a band: width (Q)   on MEMOIRE: rename the memory on show
 *   SW 1    short: input 1 <-> 2   long: store the curve into the memory on show
 *   SW 2    short: EQ on / off     long: CANCEL, back to the curves as they
 *                                         were on entering PRESET or MEMOIRE
 *
 *   Renaming (MEMOIRE page, turn ENC 3): ENC 2 moves the cursor, ENC 3 picks
 *   the letter, SW 1 validates, SW 2 cancels.
 *
 * The curve widget covers the three encoder columns, so it carries every
 * reading; the encoders only get text when no widget is on show.
 *
 * The real parameters (gains, widths, volume, input, link, bypass) are ports
 * of their own, never assigned: the host saves them, the factory presets and
 * the web page move them, and the knobs write back through the kx
 * change-request feature.
 *
 * PORT LAYOUT: new in BUILD26 (fresh URI, no pedalboard holds the old one).
 * From here on it is frozen again -- new ports go at the END.
 *
 * No libm.
 */

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <lv2/lv2plug.in/ns/lv2core/lv2.h>
#include <lv2/lv2plug.in/ns/ext/state/state.h>
#include <lv2/lv2plug.in/ns/ext/worker/worker.h>
#include <lv2/lv2plug.in/ns/ext/urid/urid.h>
#include <lv2/lv2plug.in/ns/ext/atom/atom.h>
#include "lv2-hmi.h"
#include "control-input-port-change-request.h"

/* Two editions from this one source. EQ10S is a page of its own, with its two footswitches. EQ10 SUB
   (EQ_FEET 0, built by "make sub") is the same equaliser for a SUB-PAGE of somebody else's page: on the
   Dwarf the footswitches belong to the page, so it does without them - what the feet did is three more
   stops on encoder 1's ring (INPUT, EQ, STORE), and the two switch cells give their place to a status line.
   The ports are the same; the switch ports are simply left without an assignment. */
#ifndef EQ_FEET
#define EQ_FEET 1
#endif
#ifndef EQ_ID
#define EQ_ID "eq10s"
#endif
#define PLUGIN_URI "http://moddevices.com/plugins/remy/" EQ_ID
#define STATE_KEY  PLUGIN_URI "#memories"

/* Version tag readable with: grep -ao 'BUILD_TAG=[A-Z0-9_]*' eq10s.so */
#ifndef EQ_BUILD_TAG
#define EQ_BUILD_TAG "EQ10S_BUILD0_AARCH64_00000000"   /* the Makefile gives the real one */
#endif
__attribute__((used)) static const volatile char build_tag[] = "BUILD_TAG=" EQ_BUILD_TAG;

/* ---------------------------------------------------------------- ports -- */

enum {
    PORT_IN1 = 0, PORT_OUT1, PORT_IN2, PORT_OUT2,
    PORT_SW1,            /*  4  footswitch, momentary                      */
    PORT_SW2,            /*  5  footswitch, momentary                      */
    PORT_ENC1,           /*  6  encoder, continuous 0..1, read in detents  */
    PORT_ENC2,           /*  7                                             */
    PORT_ENC3,           /*  8                                             */
    PORT_BYPASS,         /*  9  EQ off (soft: the host's bypass is apart)  */
    PORT_VOLUME,         /* 10                                             */
    PORT_INPUT,          /* 11  which input the knobs edit                 */
    PORT_LINK,           /* 12  both inputs share one curve                */
    PORT_MEMORY,         /* 13  symbol "preset": memory 0..7, web page     */
    PORT_STORE,          /* 14  web page: store into that memory           */
    PORT_GAIN1_0,        /* 15..24 */
    PORT_Q1_0  = PORT_GAIN1_0 + 10,   /* 25..34 */
    PORT_GAIN2_0 = PORT_Q1_0 + 10,    /* 35..44 */
    PORT_Q2_0  = PORT_GAIN2_0 + 10,   /* 45..54 */
    PORT_CUR_BAND = PORT_Q2_0 + 10,   /* 55 outputs */
    PORT_CUR_GAIN,       /* 56 */
    PORT_CUR_Q,          /* 57 */
    PORT_W_STATE,        /* 58 */
    PORT_W_SENDS,        /* 59 */
    PORT_FACT1,          /* 60  web page: a factory curve for input 1 (0 = none; goes back to 0 once taken) */
    PORT_FACT2,          /* 61  the same for input 2                       */
    PORT_PN_SHOW,        /* 62  show the page's name when the page appears */
    PORT_PN1_0,          /* 63..78  the page's name, one character a port  */
    PORT_PN1_15 = PORT_PN1_0 + 15,
    PORT_COUNT           /* 79 */
};
#define N_IN 2
#define PORT_OF_GAIN_IN(i,b) ((uint32_t)(((i) ? PORT_GAIN2_0 : PORT_GAIN1_0) + (b)))
#define PORT_OF_Q_IN(i,b)    ((uint32_t)(((i) ? PORT_Q2_0    : PORT_Q1_0)    + (b)))

/* the five hardware addressings */
enum { SLOT_SW1 = 0, SLOT_SW2, SLOT_ENC1, SLOT_ENC2, SLOT_ENC3, N_ADDR };
static int addr_slot(uint32_t port)
{
    if (port >= PORT_SW1 && port <= PORT_ENC3) return (int)(port - PORT_SW1);
    return -1;
}

/* ----------------------------------------------------------------- model -- */

#define N_BANDS    10
#define N_MEM       8
#define N_FACTORY   8
#define NAME_LEN    8
#define CURSOR_OK      NAME_LEN        /* past the eight letters: OK, then CANCEL */
#define CURSOR_CANCEL (NAME_LEN + 1)

/* encoder 1's ring: the ten bands, then the pages. The last three are the feet's work, for the edition
   that has no feet. */
enum { POS_VOLUME = N_BANDS, POS_PRESET, POS_MEMORY, POS_LINK, POS_LEARN, POS_INPUT, POS_EQ, POS_STORE, POS_ALL };
#define N_POS (EQ_FEET ? POS_INPUT : POS_ALL)

static const float band_freq[N_BANDS] = {
    31.25f, 62.5f, 125.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f, 16000.f
};
static const char* const band_name[N_BANDS] = {
    "31HZ", "63HZ", "125HZ", "250HZ", "500HZ", "1KHZ", "2KHZ", "4KHZ", "8KHZ", "16KHZ"
};

#define GAIN_MIN  (-12.0f)
#define GAIN_MAX   ( 12.0f)
#define GAIN_STEP  (  0.1f)
#define Q_MIN      (  0.5f)
#define Q_MAX      (  8.0f)
#define Q_STEP     (  0.1f)
#define VOL_MIN   (-24.0f)
#define VOL_MAX   (  6.0f)
#define VOL_STEP  (  0.1f)
#define LIM_T       0.7f

/* the letters a name may hold, in the order ENC 3 walks them */
static const char name_chars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.";
#define N_CHARS ((int)(sizeof name_chars - 1))

typedef struct {
    float gain_db[N_BANDS];
    float q[N_BANDS];
} Curve;

#define STORE_MAGIC   0x45513153u    /* 'EQ1S' */
#define STORE_VERSION 4u

typedef struct {
    uint32_t magic, version;
    Curve    mem[N_MEM];
    char     name[N_MEM][12];        /* NAME_LEN + nul, padded */
} Store;

/* ------------------------------------------------------------------ math -- */

#define PI_F      3.14159265358979f
#define TWO_OVER_PI 0.63661977236758f
#define LN2_F     0.69314718055995f
#define LOG2_10   3.32192809488736f

static float exp_small(float y)
{
    float t = 1.f, s = 1.f;
    for (int i = 1; i <= 8; ++i) { t *= y / (float)i; s += t; }
    return s;
}

/* 2^x for any x in the range used here (-4..1): halve until small */
static float pow2f(float x)
{
    int k = 0;
    while (x < -1.f) { x += 1.f; ++k; }
    float r = exp_small(x * LN2_F);
    while (k-- > 0) r *= 0.5f;
    return r;
}

static float db_to_lin40(float db) { return pow2f(db * (LOG2_10 / 40.f)); }

static void sincos_pos(float x, float* so, float* co)
{
    const int   k = (int)(x * TWO_OVER_PI + 0.5f);
    const float r = x - (float)k * (PI_F * 0.5f);
    const float r2 = r * r;
    const float s = r * (1.f - r2 * (1.f / 6.f - r2 * (1.f / 120.f - r2 / 5040.f)));
    const float c = 1.f - r2 * (0.5f - r2 * (1.f / 24.f - r2 * (1.f / 720.f - r2 / 40320.f)));
    switch (k & 3) {
    case 0: *so =  s; *co =  c; break;
    case 1: *so =  c; *co = -s; break;
    case 2: *so = -s; *co = -c; break;
    default:*so = -c; *co =  s; break;
    }
}

static float clampf(float v, float lo, float hi) { return (v < lo) ? lo : (v > hi) ? hi : v; }
static float absf(float v) { return (v < 0.f) ? -v : v; }
static float round_tenth(float v)
{
    return (float)((int)(v * 10.f + (v < 0.f ? -0.5f : 0.5f))) / 10.f;
}

/* ---------------------------------------------------------------- biquad -- */

typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
    int   active;
} Biquad;

static void biquad_peaking(Biquad* f, float sinw, float cosw, float gain_db, float q)
{
    if (gain_db > -0.01f && gain_db < 0.01f) {
        f->b0 = 1.f; f->b1 = 0.f; f->b2 = 0.f; f->a1 = 0.f; f->a2 = 0.f;
        f->active = 0;
        return;
    }
    const float A     = db_to_lin40(gain_db);
    const float alpha = sinw / (2.f * q);
    const float inv   = 1.f / (1.f + alpha / A);
    f->b0 = (1.f + alpha * A) * inv;
    f->b1 = (-2.f * cosw)     * inv;
    f->b2 = (1.f - alpha * A) * inv;
    f->a1 = (-2.f * cosw)     * inv;
    f->a2 = (1.f - alpha / A) * inv;
    f->active = 1;
}

#define DENORM 1e-25f
static inline float biquad_run(Biquad* f, float x)
{
    const float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    if (absf(f->z1) < DENORM) f->z1 = 0.f;
    if (absf(f->z2) < DENORM) f->z2 = 0.f;
    return y;
}

#include "curve-widget.h"
#include "eq-learn.h"

/* --------------------------------------------------------------- timing -- */

#define BUDGET_RATE     20.0     /* screen messages a second, widget included */
#define MAX_TOKENS       4.0
#define MS_TEXT_FRESH 1000.0     /* the firmware repaints and forgets: resend  */
#define MS_LED_FRESH  1000.0     /* same for fixed LEDs (never the blinking)   */
#define MS_FLASH      1000.0     /* SAVED, CANCEL... stays up this long        */

/* Encoders. The ports are INTEGERS from 0 to 10000, starting at 5000: a
   continuous 0..1 port has only 200 detents of travel, and one knob shared by
   every band and every page runs into an end of it within a session. If the
   firmware steps an integer port by one per detent, that is 5000 detents
   either way. The detent size is taken from addressed() (range / (steps-1))
   or learned as the smallest jump ever seen, so any other stepping works too.
   All in port units. */
#define ENC_MAX     10000.0f
#define NOTCH_GUESS   50.0f      /* 201 steps over 10000 */
#define NOTCH_FLOOR    0.5f
#define RESYNC_JUMP 3000.0f      /* bigger than this is not a hand turning     */
#define MAX_DETENTS    4
#define FAST_MS       70.0       /* detents closer than this are a flick...    */
#define FAST_MULT      5         /* ...and count this many steps each          */

/* Footswitches: momentary, so a press is 1 then 0. */
#define LONG_MS      600.0
#define MEMS_MS      2000.0      /* switch 1 kept down this long: the memories      */
#define MEMS_IDLE_MS 12000.0     /* the memories close by themselves after this     */
#define PENDING_MS  1000.0       /* how long a port write-back has to land     */

/* ------------------------------------------------------------- instance -- */

typedef struct {
    LV2_HMI_Addressing a;
    uint32_t caps;
    int      valid;
} Addr;

typedef struct {
    float  prev;
    int    have;
    float  notch;
    double last_ms;
} Enc;

typedef struct {
    int    state, have;
    double down_ms;
    int    long_done;
} Sw;

typedef struct {
    float  shadow;
    double pending;
} Mirror;

/* the page's name, shown on a tab of the drawn screen */
typedef struct {
    char    name[17];
    int     show;                /* the pn_show port */
    int     fresh;               /* written by widget_shown() and by run(): the tab comes up */
    double  t;                   /* seconds it still has */
    double  last_ms;             /* when the screen was last drawn */
    int     kept;                /* the rows under it are set aside */
    uint8_t under[12 * 16], over[12 * 16];
} EqTag;

enum { FLASH_NONE = 0, FLASH_SAVED, FLASH_CANCEL, FLASH_NAMED, FLASH_KEPT, FLASH_NEW, FLASH_REF };

typedef struct {
    double sr;
    const float* ain[N_IN];
    float*       aout[N_IN];
    const float* p[PORT_COUNT];
    float*       o[PORT_COUNT];
    float        neutral_in, neutral_out;

    const LV2_HMI_WidgetControl*               hmi;
    const ALABS_HMI_WidgetDraw*                wdraw;
    const LV2_ControlInputPort_Change_Request* portreq;
    LV2_Worker_Schedule*                       sched;
    CurveW cw;
    EqTag  tag;
    Addr   addr[N_ADDR];
    char   mem_path[512];
    int    disk_loaded;

    /* time and budget */
    uint64_t frames;
    double   ms, tokens, last_text_fresh, last_led_fresh;

    /* audio */
    Biquad filt[N_IN][N_BANDS];
    float  sinw[N_BANDS], cosw[N_BANDS];
    int    usable[N_BANDS];

    /* model */
    Store  store;
    Curve  live[N_IN];
    Curve  snap[N_IN];           /* CANCEL brings these back */
    int    snap_valid;
    float  volume_db, volume_lin;
    int    in_sel, link, bypass;
    int    pos;                  /* where the ring is parked */
    int    mem;                  /* memory on show, 0..7 */
    int    factory[N_IN];        /* last factory curve each input took */
    int    first;

    /* switch 1 held: what letting go would do (0 nothing yet, 1 STORE, 2 MEMS) and how far along */
    int    hold_stage;
    float  hold_fill;

    /* the memories, walked at the foot: switch 1 next / previous, switch 2 loads */
    int    mems;                 /* the list is open */
    int    mems_idx;             /* the one in hand, 0..7 */
    int    store_idx;            /* the STORE page: the memory that would be written, 0..7 */
    int    mems_held;            /* opened by a hold that has not been let go yet */
    double mems_until;           /* it closes by itself then */

    /* LEARN: listening, then BEFORE against AFTER (eq-learn.h) */
    Learn  learn;
    Ref    ref;
    char   ref_path[512];

    /* renaming */
    int    editing;
    int    cursor;
    char   edit_name[12];

    /* flash message in the header */
    int    flash;
    double flash_until;

    /* hardware */
    Enc    enc[3];
    Sw     sw[2];
    float  prev_store;
    int    addr_dirty;           /* an addressing arrived: resend its text */

    /* host mirrors */
    Mirror m_g[N_IN][N_BANDS], m_q[N_IN][N_BANDS];
    Mirror m_vol, m_in, m_link, m_bypass, m_mem;
    Mirror m_fact[N_IN], m_store;
    int    push_all;

    /* text caches for encoders and footswitches: [slot][label,value,unit] */
    char   txt[N_ADDR][3][24];
    float  sent_indic[N_ADDR];
    int    led_colour[2], led_blink[2];
    int    led_sent_colour[2], led_sent_blink[2];
} Eq;

/* -------------------------------------------------------------- factory -- */

static const char* const factory_name[N_FACTORY] = {
    "FLAT", "AC GTR", "ANTI-FB", "PERC", "VOICE", "VOICELO", "DYN MIC", "CON MIC"
};
static const float factory_gain[N_FACTORY][N_BANDS] = {
    {  0,  0,  0,  0,  0,  0,  0,  0,  0,  0 },
    { -6, -4, -3, -2.5f, -1, -2, -3, 1.5f, 2, 1 },
    { -12, -9, -6, -3, 0, 0, -1, 0, 1, 0 },
    { -3,  4,  3, -3, -2, 0, 1, 3, 3, 1 },
    { -9, -6, -3, -2, 0, 1, 2.5f, 3, 2, 1 },
    { -9, -4,  1, -2, -1, 1, 3, 3.5f, 2.5f, 1 },
    { -6, -3,  0, -1, 0, 1, 2, 3, 4, 3 },
    { -6, -3, -1, -1, 0, 0, 1, 0, -2, -3 }
};
static const float factory_q[N_FACTORY][N_BANDS] = {
    { 1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f },
    { 1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,2.8f,1.4f,1.4f,1.4f },
    { 1.4f,1.4f,2.0f,2.0f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f },
    { 1.4f,2.0f,2.0f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f },
    { 1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f },
    { 1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f },
    { 1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f },
    { 1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f,1.4f }
};

static void factory_curve(int f, Curve* c)
{
    for (int b = 0; b < N_BANDS; ++b) {
        c->gain_db[b] = factory_gain[f][b];
        c->q[b]       = factory_q[f][b];
    }
}

static int curve_same(const Curve* a, const Curve* b)
{
    for (int i = 0; i < N_BANDS; ++i)
        if (absf(a->gain_db[i] - b->gain_db[i]) > 0.01f || absf(a->q[i] - b->q[i]) > 0.01f)
            return 0;
    return 1;
}

/* ----------------------------------------------------------- formatting -- */

/* Signed tenths, sign written by hand: "%+d" of t / 10 prints "+0" for
   anything between -0.9 and -0.1. */
static void fmt_tenths(char* buf, size_t n, float v, const char* post)
{
    int t = (int)(v * 10.f + (v < 0.f ? -0.5f : 0.5f));
    const char sign = (t < 0) ? '-' : '+';
    if (t < 0) t = -t;
    snprintf(buf, n, "%c%d.%d%s", sign, t / 10, t % 10, post);
}

static void fmt_q(char* buf, size_t n, float q)
{
    const int t = (int)(q * 10.f + 0.5f);
    snprintf(buf, n, "Q%d.%d", t / 10, t % 10);
}

/* the name with trailing blanks dropped, or "MEM n" if it is all blank */
static void mem_name(const Eq* s, int m, char* buf, size_t n)
{
    char t[12];
    snprintf(t, sizeof t, "%s", s->store.name[m]);
    int k = (int)strlen(t);
    while (k > 0 && t[k - 1] == ' ') t[--k] = '\0';
    if (k == 0) snprintf(buf, n, "MEM %d", m + 1);
    else        snprintf(buf, n, "%s", t);
}

static int mem_dirty(const Eq* s)
{
    return !curve_same(&s->live[s->in_sel], &s->store.mem[s->mem]);
}

static int factory_dirty(const Eq* s)
{
    Curve c;
    factory_curve(s->factory[s->in_sel], &c);
    return !curve_same(&s->live[s->in_sel], &c);
}

/* ---------------------------------------------------------- filter set -- */

static void retune_one(Eq* s, int i, int b)
{
    if (!s->usable[b]) { s->filt[i][b].active = 0; return; }
    biquad_peaking(&s->filt[i][b], s->sinw[b], s->cosw[b],
                   s->live[i].gain_db[b], s->live[i].q[b]);
}

static void retune_all(Eq* s)
{
    for (int i = 0; i < N_IN; ++i)
        for (int b = 0; b < N_BANDS; ++b) retune_one(s, i, b);
}

static float softclip(float x)
{
    const float a = (x < 0.f) ? -x : x;
    if (a <= LIM_T) return x;
    const float sg = (x < 0.f) ? -1.f : 1.f;
    const float u = (a - LIM_T) / (1.f - LIM_T);
    return sg * (LIM_T + (1.f - LIM_T) * (u / (1.f + u)));
}

static float db_to_lin(float db)
{
    if (db <= VOL_MIN + 0.01f) return 0.f;
    return pow2f(db * (LOG2_10 / 20.f));
}

/* --------------------------------------------------------- host mirrors -- */
/* A plugin may not write its own input ports; the kx change-request asks the
   host to. shadow = what we believe the host holds; pending = a request in
   flight, so our own write landing is not taken for a hand in the web page. */

static void push(Eq* s, uint32_t index, float v, Mirror* m)
{
    if (m->shadow == v) return;
    if (!s->portreq || !s->portreq->request_change) { m->shadow = v; return; }
    if (s->portreq->request_change(s->portreq->handle, index, v)
        == LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS) {
        m->shadow  = v;
        m->pending = s->ms + PENDING_MS;
    }
}

/* returns 1 and writes *out when the host moved the port by itself */
static int adopt(Eq* s, float now, Mirror* m, float* out)
{
    if (m->pending != 0.0) {
        if (now == m->shadow || s->ms > m->pending) m->pending = 0.0;
        return 0;
    }
    if (now == m->shadow) return 0;
    m->shadow = now;
    *out = now;
    return 1;
}

static void push_band_in(Eq* s, int i, int b)
{
    push(s, PORT_OF_GAIN_IN(i, b), s->live[i].gain_db[b], &s->m_g[i][b]);
    push(s, PORT_OF_Q_IN(i, b),    s->live[i].q[b],       &s->m_q[i][b]);
}

static void mirror_band(Eq* s, int from, int b)
{
    if (!s->link) return;
    const int to = from ? 0 : 1;
    if (s->live[to].gain_db[b] == s->live[from].gain_db[b] &&
        s->live[to].q[b]       == s->live[from].q[b]) return;
    s->live[to].gain_db[b] = s->live[from].gain_db[b];
    s->live[to].q[b]       = s->live[from].q[b];
    retune_one(s, to, b);
    push_band_in(s, to, b);
}

static void band_changed(Eq* s, int b)
{
    retune_one(s, s->in_sel, b);
    push_band_in(s, s->in_sel, b);
    mirror_band(s, s->in_sel, b);
}

static void apply_curve_to(Eq* s, int i, const Curve* c)
{
    const int keep = s->in_sel;
    s->in_sel = i;
    for (int b = 0; b < N_BANDS; ++b) {
        s->live[i].gain_db[b] = c->gain_db[b];
        s->live[i].q[b]       = c->q[b];
        band_changed(s, b);
    }
    s->in_sel = keep;
}

static void apply_curve(Eq* s, const Curve* c) { apply_curve_to(s, s->in_sel, c); }

static int adopt_ports(Eq* s)
{
    int changed = 0;
    float v;
    for (int i = 0; i < N_IN; ++i)
        for (int b = 0; b < N_BANDS; ++b) {
            if (adopt(s, clampf(*s->p[PORT_OF_GAIN_IN(i, b)], GAIN_MIN, GAIN_MAX), &s->m_g[i][b], &v)) {
                s->live[i].gain_db[b] = v; retune_one(s, i, b); mirror_band(s, i, b); changed = 1;
            }
            if (adopt(s, clampf(*s->p[PORT_OF_Q_IN(i, b)], Q_MIN, Q_MAX), &s->m_q[i][b], &v)) {
                s->live[i].q[b] = v; retune_one(s, i, b); mirror_band(s, i, b); changed = 1;
            }
        }
    if (adopt(s, clampf(*s->p[PORT_VOLUME], VOL_MIN, VOL_MAX), &s->m_vol, &v)) {
        s->volume_db = v; s->volume_lin = db_to_lin(v); changed = 1;
    }
    if (adopt(s, (*s->p[PORT_INPUT] > 0.5f) ? 1.f : 0.f, &s->m_in, &v)) {
        s->in_sel = (int)v; changed = 1;
    }
    if (adopt(s, (*s->p[PORT_LINK] > 0.5f) ? 1.f : 0.f, &s->m_link, &v)) {
        s->link = (int)v;
        if (s->link)
            for (int b = 0; b < N_BANDS; ++b) mirror_band(s, s->in_sel, b);
        changed = 1;
    }
    if (adopt(s, (*s->p[PORT_BYPASS] > 0.5f) ? 1.f : 0.f, &s->m_bypass, &v)) {
        s->bypass = (int)v; changed = 1;
    }
    return changed;
}

static void all_to_ports(Eq* s)
{
    for (int i = 0; i < N_IN; ++i)
        for (int b = 0; b < N_BANDS; ++b) push_band_in(s, i, b);
    push(s, PORT_VOLUME, s->volume_db, &s->m_vol);
    push(s, PORT_INPUT,  (float)s->in_sel, &s->m_in);
    push(s, PORT_LINK,   (float)s->link, &s->m_link);
    push(s, PORT_BYPASS, (float)s->bypass, &s->m_bypass);
    push(s, PORT_MEMORY, (float)s->mem, &s->m_mem);
}

/* ------------------------------------------------------------ persistence -- */

static void store_defaults(Store* st)
{
    memset(st, 0, sizeof *st);
    st->magic = STORE_MAGIC;
    st->version = STORE_VERSION;
    for (int m = 0; m < N_MEM; ++m) {
        for (int b = 0; b < N_BANDS; ++b) { st->mem[m].gain_db[b] = 0.f; st->mem[m].q[b] = 1.4f; }
        memset(st->name[m], ' ', NAME_LEN);
        st->name[m][NAME_LEN] = '\0';
    }
}

static int store_valid(const Store* st)
{
    if (st->magic != STORE_MAGIC || st->version != STORE_VERSION) return 0;
    for (int m = 0; m < N_MEM; ++m) {
        if (st->name[m][NAME_LEN] != '\0') return 0;
        for (int c = 0; c < NAME_LEN; ++c)
            if (!strchr(name_chars, st->name[m][c]) || st->name[m][c] == '\0') return 0;
    }
    return 1;
}

/* Memories live OUTSIDE the bundle: installing a new build removes the
   bundle folder, and with it anything stored inside. /data survives.
   (EQ_DATA_DIR is there for the tests, which must not write on the machine that runs them.) */
#ifndef EQ_DATA_DIR
#define EQ_DATA_DIR "/data"
#endif
static void choose_mem_path(Eq* s, const char* bundle)
{
    if (access(EQ_DATA_DIR, W_OK) == 0) {
        mkdir(EQ_DATA_DIR "/remy", 0755);
        if (access(EQ_DATA_DIR "/remy", W_OK) == 0) {
            snprintf(s->mem_path, sizeof s->mem_path, EQ_DATA_DIR "/remy/" EQ_ID "-memories.bin");
            return;
        }
    }
    snprintf(s->mem_path, sizeof s->mem_path, "%s%s" EQ_ID "-memories.bin",
             bundle ? bundle : "./",
             (bundle && bundle[0] && bundle[strlen(bundle) - 1] == '/') ? "" : "/");
}

/* MY REF lives beside the memories, in a file of its own (the memories' file keeps its format) */
static void ref_to_disk(const Eq* s)          /* worker thread only */
{
    char tmp[544];
    snprintf(tmp, sizeof tmp, "%s.tmp", s->ref_path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return;
    const int ok = (fwrite(&s->ref, 1, sizeof s->ref, f) == sizeof s->ref);
    fclose(f);
    if (ok) rename(tmp, s->ref_path);
    else    remove(tmp);
}

static void ref_from_disk(Eq* s)
{
    Ref tmp;
    FILE* f = fopen(s->ref_path, "rb");
    if (!f) return;
    const size_t n = fread(&tmp, 1, sizeof tmp, f);
    fclose(f);
    if (n == sizeof tmp && tmp.magic == REF_MAGIC) s->ref = tmp;
}

static void store_to_disk(const Eq* s)        /* worker thread only */
{
    char tmp[544];
    snprintf(tmp, sizeof tmp, "%s.tmp", s->mem_path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return;
    const int ok = (fwrite(&s->store, 1, sizeof s->store, f) == sizeof s->store);
    fclose(f);
    if (ok) rename(tmp, s->mem_path);
    else    remove(tmp);
}

static int store_from_disk(Eq* s)
{
    FILE* f = fopen(s->mem_path, "rb");
    if (!f) return 0;
    Store tmp;
    const size_t n = fread(&tmp, 1, sizeof tmp, f);
    fclose(f);
    if (n != sizeof tmp || !store_valid(&tmp)) return 0;
    s->store = tmp;
    return 1;
}

enum { WORK_MEMORIES = 1u, WORK_REF = 2u };
static void save_soon_what(Eq* s, uint32_t tag)
{
    if (s->sched) s->sched->schedule_work(s->sched->handle, sizeof tag, &tag);
}
static void save_soon(Eq* s) { save_soon_what(s, WORK_MEMORIES); }

static LV2_Worker_Status work(LV2_Handle h, LV2_Worker_Respond_Function respond,
                              LV2_Worker_Respond_Handle handle, uint32_t size, const void* data)
{
    (void)respond; (void)handle;
    if (size == sizeof(uint32_t) && data && *(const uint32_t*)data == WORK_REF) ref_to_disk((const Eq*)h);
    else store_to_disk((const Eq*)h);
    return LV2_WORKER_SUCCESS;
}

static LV2_Worker_Status work_response(LV2_Handle h, uint32_t size, const void* body)
{
    (void)h; (void)size; (void)body;
    return LV2_WORKER_SUCCESS;
}

/* ------------------------------------------------------------- hardware -- */

/* How many detents a change on an encoder was worth. */
static int enc_read(Eq* s, int k, float v)
{
    Enc* e = &s->enc[k];
    v = clampf(v, 0.f, ENC_MAX);
    if (!e->have) { e->have = 1; e->prev = v; return 0; }
    const float d = v - e->prev;
    if (d == 0.f) return 0;
    e->prev = v;
    const float mag = absf(d);
    if (mag > RESYNC_JUMP) return 0;
    if (mag > NOTCH_FLOOR && mag < e->notch) e->notch = mag;
    int n = (int)(mag / e->notch + 0.5f);
    if (n < 1) n = 1;
    if (n > MAX_DETENTS) n = MAX_DETENTS;
    return (d < 0.f) ? -n : n;
}

/* a quick run of detents counts several steps each; never used on lists */
static int accel(Eq* s, int k, int n)
{
    const double gap = s->ms - s->enc[k].last_ms;
    s->enc[k].last_ms = s->ms;
    return (gap < FAST_MS) ? n * FAST_MULT : n;
}

/* 0 nothing, 1 short press (on release), 2 long press (once, while held) */
static int sw_read(Eq* s, int k, float v)
{
    Sw* w = &s->sw[k];
    const int st = (v > 0.5f) ? 1 : 0;
    if (!w->have) { w->have = 1; w->state = st; w->long_done = 1; return 0; }
    if (st != w->state) {
        w->state = st;
        if (st) { w->down_ms = s->ms; w->long_done = 0; return 0; }
        if (!w->long_done) { w->long_done = 1; return 1; }
        return 0;
    }
    if (st && !w->long_done && s->ms - w->down_ms >= LONG_MS) {
        w->long_done = 1;
        return 2;
    }
    return 0;
}

/* Switch 1 says more than a click: let go before LONG_MS it is a click (1); let go between LONG_MS
   and MEMS_MS, while STORE fills, it stores (2); kept down to MEMS_MS it opens the memories, at once (3).
   4 = nothing to do but the picture of the hold has moved (it is drawn in sixteenths). */
static int sw1_read(Eq* s, float v)
{
    Sw* w = &s->sw[0];
    const int st = (v > 0.5f) ? 1 : 0;
    if (!w->have) { w->have = 1; w->state = st; w->long_done = 1; return 0; }
    if (st != w->state) {
        int g;
        w->state = st;
        if (st) { w->long_done = 0; w->down_ms = s->ms; s->hold_stage = 0; s->hold_fill = 0.f; return 0; }
        if (w->long_done) g = s->hold_stage ? 4 : 0;
        else g = (s->ms - w->down_ms < LONG_MS) ? 1 : 2;
        w->long_done = 1;
        s->mems_held = 0;
        s->hold_stage = 0; s->hold_fill = 0.f;
        return g;
    }
    if (!st) return 0;
    {
        const double held = s->ms - w->down_ms;
        const int was = s->hold_stage;
        const int old16 = (int)(s->hold_fill * 16.f);
        int g, stage;
        float fill;
        if (held >= MEMS_MS)      { stage = 2; fill = 0.f; }
        else if (held >= LONG_MS) { stage = 1; fill = (float)((held - LONG_MS) * (1.0 / (MEMS_MS - LONG_MS))); }
        else                      { stage = 0; fill = 0.f; }
        g = (stage != was || (int)(fill * 16.f) != old16) ? 4 : 0;
        s->hold_stage = stage; s->hold_fill = fill;
        if (stage == 2 && !w->long_done) { w->long_done = 1; return 3; }
        return g;
    }
}

static void flash(Eq* s, int what)
{
    s->flash = what;
    s->flash_until = s->ms + MS_FLASH;
}

static void take_snapshot(Eq* s)
{
    for (int i = 0; i < N_IN; ++i) s->snap[i] = s->live[i];
    s->snap_valid = 1;
}

/* ----------------------------------------------------------- the gestures -- */

static void set_pos(Eq* s, int p)
{
    if (p == s->pos) return;
    s->pos = p;
    if (p == POS_PRESET || p == POS_MEMORY) take_snapshot(s);
    if (p == POS_STORE) s->store_idx = s->mem;
}

static void edit_begin(Eq* s)
{
    s->editing = 1;
    s->cursor = 0;
    snprintf(s->edit_name, sizeof s->edit_name, "%s", s->store.name[s->mem]);
}

static void edit_end(Eq* s, int keep)
{
    if (keep) {
        memcpy(s->store.name[s->mem], s->edit_name, NAME_LEN);
        s->store.name[s->mem][NAME_LEN] = '\0';
        save_soon(s);
        flash(s, FLASH_NAMED);
    } else {
        flash(s, FLASH_KEPT);
    }
    s->editing = 0;
}

static void edit_char(Eq* s, int n)
{
    const char* at = strchr(name_chars, s->edit_name[s->cursor]);
    int i = at ? (int)(at - name_chars) : 0;
    i = ((i + n) % N_CHARS + N_CHARS) % N_CHARS;
    s->edit_name[s->cursor] = name_chars[i];
}

static void store_memory(Eq* s)
{
    s->store.mem[s->mem] = s->live[s->in_sel];
    save_soon(s);
    flash(s, FLASH_SAVED);
}

/* ---- LEARN: the target the proposal aims at, or NULL when there is none to aim at ---- */
static const float* learn_aim(const Eq* s, int target, int in)
{
    if (target == TGT_GUITAR || target == TGT_VOICE) return learn_target[target];
    if (target == TGT_MINE && s->ref.have[in]) return s->ref.db[in];
    return NULL;
}

/* thirty seconds have been heard: MY REF is kept, or the proposal plays and is compared */
static void learn_done(Eq* s)
{
    Learn* l = &s->learn;
    if (l->target == TGT_SET) {
        for (int b = 0; b < N_BANDS; ++b) s->ref.db[l->in][b] = l->level[b];
        s->ref.have[l->in] = 1;
        save_soon_what(s, WORK_REF);
        l->stage = LEARN_IDLE; l->target = TGT_MINE;
        flash(s, FLASH_REF);
        return;
    }
    l->before = s->live[l->in];
    learn_propose(l, learn_aim(s, l->target, l->in), &l->before, &l->after);
    apply_curve_to(s, l->in, &l->after);
    l->side = 1;
    l->stage = LEARN_COMPARE;
}

/* encoder 2 and 3 on the LEARN stop */
static int learn_enc2(Eq* s, int n)
{
    Learn* l = &s->learn;
    if (l->stage == LEARN_IDLE) {                    /* the target */
        const int t = (int)clampf((float)(l->target + (n > 0 ? 1 : -1)), 0.f, (float)(N_TGT - 1));
        if (t == l->target) return 0;
        l->target = t;
        return 1;
    }
    if (l->stage == LEARN_COMPARE) {                 /* left BEFORE, right AFTER: what is shown is what is heard */
        const int side = n > 0;
        if (side == l->side) return 0;
        l->side = side;
        apply_curve_to(s, l->in, side ? &l->after : &l->before);
        return 1;
    }
    return 0;
}
static int learn_enc3(Eq* s)
{
    Learn* l = &s->learn;
    if (l->stage == LEARN_IDLE) {                    /* START - if there is something to aim at */
        if (l->target != TGT_SET && !learn_aim(s, l->target, s->in_sel)) return 0;
        l->in = s->in_sel;
        learn_begin(l, s->sinw, s->cosw);
        l->stage = LEARN_LISTEN;
    } else if (l->stage == LEARN_LISTEN) {           /* STOP: nothing has changed */
        l->stage = LEARN_IDLE;
        flash(s, FLASH_CANCEL);
    } else {                                         /* KEEP what is being heard */
        l->stage = LEARN_IDLE;
        flash(s, l->side ? FLASH_NEW : FLASH_KEPT);
    }
    return 1;
}

static int on_enc1(Eq* s, int n)
{
    if (s->editing || n == 0) return 0;
    if (s->learn.stage != LEARN_IDLE) return 0;      /* listening or comparing: encoder 3 ends it first */
    int p = ((s->pos + n) % N_POS + N_POS) % N_POS;
    set_pos(s, p);
    return 1;
}

static int on_enc2(Eq* s, int n)
{
    if (n == 0) return 0;
    if (s->editing) {
        s->cursor = (int)clampf((float)(s->cursor + (n > 0 ? 1 : -1)), 0.f, (float)CURSOR_CANCEL);
        return 1;
    }
    if (s->pos == POS_LEARN) return learn_enc2(s, n);
    if (s->pos < N_BANDS) {
        float* g = &s->live[s->in_sel].gain_db[s->pos];
        const float v = clampf(round_tenth(*g + (float)accel(s, 1, n) * GAIN_STEP), GAIN_MIN, GAIN_MAX);
        if (v == *g) return 0;
        *g = v;
        band_changed(s, s->pos);
        return 1;
    }
    switch (s->pos) {
    case POS_VOLUME: {
        const float v = clampf(round_tenth(s->volume_db + (float)accel(s, 1, n) * VOL_STEP), VOL_MIN, VOL_MAX);
        if (v == s->volume_db) return 0;
        s->volume_db = v; s->volume_lin = db_to_lin(v);
        push(s, PORT_VOLUME, v, &s->m_vol);
        return 1;
    }
    case POS_PRESET: {
        int f = (int)clampf((float)(s->factory[s->in_sel] + (n > 0 ? 1 : -1)), 0.f, (float)(N_FACTORY - 1));
        if (f == s->factory[s->in_sel] && !factory_dirty(s)) return 0;
        s->factory[s->in_sel] = f;
        Curve c; factory_curve(f, &c);
        apply_curve(s, &c);
        return 1;
    }
    case POS_MEMORY: {
        int m = (int)clampf((float)(s->mem + (n > 0 ? 1 : -1)), 0.f, (float)(N_MEM - 1));
        if (m == s->mem && !mem_dirty(s)) return 0;
        s->mem = m;
        apply_curve(s, &s->store.mem[m]);
        push(s, PORT_MEMORY, (float)m, &s->m_mem);
        return 1;
    }
    case POS_LINK: {
        const int want = (n > 0) ? 1 : 0;
        if (want == s->link) return 0;
        s->link = want;
        push(s, PORT_LINK, (float)want, &s->m_link);
        if (want) for (int b = 0; b < N_BANDS; ++b) mirror_band(s, s->in_sel, b);
        return 1;
    }
    case POS_INPUT: {                    /* switch 1's click, by the hand */
        const int want = (n > 0) ? 1 : 0;
        if (want == s->in_sel) return 0;
        s->in_sel = want;
        push(s, PORT_INPUT, (float)want, &s->m_in);
        return 1;
    }
    case POS_EQ: {                       /* switch 2's click: right is ON */
        const int off = (n > 0) ? 0 : 1;
        if (off == s->bypass) return 0;
        s->bypass = off;
        push(s, PORT_BYPASS, (float)off, &s->m_bypass);
        return 1;
    }
    default: {                           /* POS_STORE: only choosing where; encoder 3 writes */
        const int m = (int)clampf((float)(s->store_idx + (n > 0 ? 1 : -1)), 0.f, (float)(N_MEM - 1));
        if (m == s->store_idx) return 0;
        s->store_idx = m;
        return 1;
    }
    }
}

static int on_enc3(Eq* s, int n)
{
    if (n == 0) return 0;
    if (s->editing) {                    /* on OK or CANCEL, turning is saying so */
        if (s->cursor == CURSOR_OK) edit_end(s, 1);
        else if (s->cursor == CURSOR_CANCEL) edit_end(s, 0);
        else edit_char(s, n);
        return 1;
    }
    if (s->pos == POS_LEARN) return learn_enc3(s);
    if (s->pos < N_BANDS) {
        float* q = &s->live[s->in_sel].q[s->pos];
        const float v = clampf(round_tenth(*q + (float)accel(s, 2, n) * Q_STEP), Q_MIN, Q_MAX);
        if (v == *q) return 0;
        *q = v;
        band_changed(s, s->pos);
        return 1;
    }
    if (s->pos == POS_MEMORY) { edit_begin(s); return 1; }   /* first detent opens */
    if (s->pos == POS_STORE) {           /* turning is saying so: the curve heard goes into the memory shown */
        s->mem = s->store_idx;
        push(s, PORT_MEMORY, (float)s->mem, &s->m_mem);
        store_memory(s);
        return 1;
    }
    if (s->pos == POS_PRESET && !EQ_FEET) {                  /* switch 2 held: back to what played on arriving */
        if (s->snap_valid)
            for (int i = 0; i < N_IN; ++i) apply_curve_to(s, i, &s->snap[i]);
        flash(s, FLASH_CANCEL);
        return 1;
    }
    return 0;
}

static int on_sw1(Eq* s, int g)
{
    int changed = 0;
    if (g == 4) changed = 1;
    else if (g && s->editing) { edit_end(s, 1); changed = 1; }
    else if (g && s->mems) {
        if (g == 3) s->mems = 0;                               /* held again: out */
        else {
            s->mems_idx = (s->mems_idx + (g == 1 ? 1 : N_MEM - 1)) % N_MEM;   /* click: next; a longer press: previous */
            s->mems_until = s->ms + MEMS_IDLE_MS;
        }
        return 1;
    }
    else if (g == 3) {
        s->mems = 1; s->mems_idx = s->mem; s->mems_held = 1;
        s->mems_until = s->ms + MEMS_IDLE_MS;
        return 1;
    }
    else if (g == 1) {
        s->in_sel ^= 1;
        push(s, PORT_INPUT, (float)s->in_sel, &s->m_in);
        changed = 1;
    }
    else if (g == 2) { store_memory(s); changed = 1; }
    if (s->mems && s->ms >= s->mems_until) { s->mems = 0; changed = 1; }
    return changed;
}

static int on_sw2(Eq* s, int g)
{
    if (!g) return 0;
    if (s->editing) { edit_end(s, 0); return 1; }
    if (s->mems) {                                             /* click: the one in hand plays; held: out */
        s->mems = 0;
        if (g == 1) {
            s->mem = s->mems_idx;
            apply_curve(s, &s->store.mem[s->mem]);
            push(s, PORT_MEMORY, (float)s->mem, &s->m_mem);
        }
        return 1;
    }
    if (g == 1) {
        s->bypass ^= 1;
        push(s, PORT_BYPASS, (float)s->bypass, &s->m_bypass);
    } else {
        if (s->snap_valid)
            for (int i = 0; i < N_IN; ++i) apply_curve_to(s, i, &s->snap[i]);
        flash(s, FLASH_CANCEL);
    }
    return 1;
}

/* ------------------------------------------------------------- HMI text -- */

static int budget_take(Eq* s, int mandatory)
{
    if (s->tokens >= 1.0) { s->tokens -= 1.0; return 1; }
    if (mandatory) { s->tokens -= 1.0; if (s->tokens < -10.0) s->tokens = -10.0; return 1; }
    return 0;
}

static int slot_live(const Eq* s, int k) { return s->hmi && s->addr[k].valid; }
static int has_cap(const Eq* s, int k, uint32_t c)
{
    return s->addr[k].caps == 0u || (s->addr[k].caps & c);   /* 0 = not reported */
}

/* which = 0 label, 1 value, 2 unit */
static void put_text(Eq* s, int k, int which, const char* t, int force)
{
    if (!slot_live(s, k)) return;
    static const uint32_t cap[3] = { LV2_HMI_AddressingCapability_Label,
                                     LV2_HMI_AddressingCapability_Value,
                                     LV2_HMI_AddressingCapability_Unit };
    if (!has_cap(s, k, cap[which])) return;
    if (!force && !strcmp(s->txt[k][which], t)) return;
    if (!budget_take(s, 0)) return;            /* starved: try again next pass */
    const LV2_HMI_WidgetControl_Handle h = (LV2_HMI_WidgetControl_Handle)s->hmi->handle;
    if (which == 0)      s->hmi->set_label(h, s->addr[k].a, t);
    else if (which == 1) s->hmi->set_value(h, s->addr[k].a, t);
    else                 s->hmi->set_unit(h, s->addr[k].a, t);
    snprintf(s->txt[k][which], sizeof s->txt[k][which], "%s", t);
}

static void put_indic(Eq* s, int k, float v, int force)
{
    if (!slot_live(s, k) || !has_cap(s, k, LV2_HMI_AddressingCapability_Indicator)) return;
    if (!force && absf(s->sent_indic[k] - v) < 0.004f) return;
    if (!budget_take(s, 0)) return;
    s->hmi->set_indicator((LV2_HMI_WidgetControl_Handle)s->hmi->handle, s->addr[k].a, v);
    s->sent_indic[k] = v;
}

/* what encoder 3 does on a page: nothing on most */
static const char* const learn_target_name[N_TGT] = { "GUITAR", "VOICE", "MY REF", "SET REF" };

static const char* page_third(const Eq* s)
{
    const int pos = s->pos;
    if (pos == POS_LEARN)
        return s->learn.stage == LEARN_LISTEN ? "STOP" : s->learn.stage == LEARN_COMPARE ? "KEEP"
             : (s->learn.target == TGT_SET || learn_aim(s, s->learn.target, s->in_sel)) ? "START" : "-";
    return pos == POS_MEMORY ? "RENAME" : pos == POS_STORE ? "SAVE" : (pos == POS_PRESET && !EQ_FEET) ? "UNDO" : "-";
}

/* the readings, shared by the encoder text and the widget header */
static void readings(const Eq* s, char* left, char* mid, char* right, size_t n)
{
    left[0] = mid[0] = right[0] = '\0';
    if (s->pos < N_BANDS) {
        snprintf(left, n, "%s", band_name[s->pos]);
        fmt_tenths(mid, n, s->live[s->in_sel].gain_db[s->pos], "");
        fmt_q(right, n, s->live[s->in_sel].q[s->pos]);
    } else if (s->pos == POS_VOLUME) {
        snprintf(left, n, "VOLUME");
        fmt_tenths(right, n, s->volume_db, "DB");
    } else if (s->pos == POS_PRESET) {
        snprintf(left, n, "PRESET");
        snprintf(right, n, "%s%s", factory_name[s->factory[s->in_sel]], factory_dirty(s) ? "*" : "");
    } else if (s->pos == POS_MEMORY) {
        char nm[16];
        mem_name(s, s->mem, nm, sizeof nm);
        snprintf(left, n, "MEM %d", s->mem + 1);
        snprintf(right, n, "%s%s", nm, mem_dirty(s) ? "*" : "");
    } else if (s->pos == POS_LINK) {
        snprintf(left, n, "LINK");
        snprintf(right, n, "%s", s->link ? "LINKED" : "SPLIT");
    } else if (s->pos == POS_LEARN) {
        const Learn* l = &s->learn;
        if (l->stage == LEARN_LISTEN) {
            int left_s = (int)(LEARN_S - l->heard_s + 0.999);
            snprintf(left, n, "%s", l->waiting ? "PLAY!" : "LISTEN");
            snprintf(right, n, "%d S", left_s < 0 ? 0 : left_s);
        } else if (l->stage == LEARN_COMPARE) {
            snprintf(left, n, "BEFORE");
            snprintf(right, n, "AFTER");
        } else {
            snprintf(left, n, "LEARN");
            snprintf(right, n, "%s", learn_target_name[l->target]);
        }
    } else if (s->pos == POS_INPUT) {
        snprintf(left, n, "INPUT");
        snprintf(right, n, "IN %d", s->in_sel + 1);
    } else if (s->pos == POS_EQ) {
        snprintf(left, n, "EQ");
        snprintf(right, n, "%s", s->bypass ? "OFF" : "ON");
    } else {
        char nm[16];
        mem_name(s, s->store_idx, nm, sizeof nm);
        snprintf(left, n, "TO %d", s->store_idx + 1);
        snprintf(right, n, "%s", nm);
    }
    if (s->ms < s->flash_until) {
        static const char* const word[] = { "", "SAVED", "CANCEL", "NAMED", "SAME", "NEW", "REF SET" };
        snprintf(mid, n, "%s", word[s->flash]);
        if (s->flash == FLASH_SAVED || s->flash == FLASH_NAMED) {
            snprintf(left, n, "MEM %d", s->mem + 1);
            mem_name(s, s->mem, right, n);
        }
    } else if (s->bypass) {
        snprintf(mid, n, "OFF");
    }
}

#include "eq-screen.h"

static void set_led(Eq* s, int k, int colour, int blink)
{
    s->led_colour[k] = colour;
    s->led_blink[k] = blink;
}

static void send_leds(Eq* s, int force)
{
    for (int k = 0; k < 2; ++k) {
        if (!slot_live(s, k) || !has_cap(s, k, LV2_HMI_AddressingCapability_LED)) continue;
        if (!s->hmi->set_led_with_blink) continue;
        /* fixed LEDs are re-sent each second (the firmware repaints them);
           blinking ones never, a resend restarts their phase */
        const int same = (s->led_sent_colour[k] == s->led_colour[k] &&
                          s->led_sent_blink[k] == s->led_blink[k]);
        if (same && !(force && !s->led_blink[k])) continue;
        if (!budget_take(s, 0)) return;
        s->hmi->set_led_with_blink((LV2_HMI_WidgetControl_Handle)s->hmi->handle, s->addr[k].a,
                                   (LV2_HMI_LED_Colour)s->led_colour[k],
                                   s->led_blink[k] ? 250 : 0, s->led_blink[k] ? 250 : 0);
        s->led_sent_colour[k] = s->led_colour[k];
        s->led_sent_blink[k] = s->led_blink[k];
    }
}

static void refresh_hmi(Eq* s, int force)
{
    char a[24], b[24], c[24];

    /* footswitches: their LEDs always; their text unless the drawn screen is up - it writes them itself */
    const int drawn = __atomic_load_n(&s->cw.handle, __ATOMIC_ACQUIRE) && s->cw.full;
    if (s->editing) {
        if (!drawn) {
            put_text(s, SLOT_SW1, 0, "NAME", force);   put_text(s, SLOT_SW1, 1, "OK", force);
            put_text(s, SLOT_SW2, 0, "NAME", force);   put_text(s, SLOT_SW2, 1, "CANCEL", force);
        }
        set_led(s, SLOT_SW1, LV2_HMI_LED_Colour_Green, 1);
        set_led(s, SLOT_SW2, LV2_HMI_LED_Colour_Red, 1);
    } else if (s->mems && !drawn) {
        snprintf(a, sizeof a, "MEM %d", s->mems_idx + 1);
        mem_name(s, s->mems_idx, c, sizeof c);
        put_text(s, SLOT_SW1, 0, a, force);        put_text(s, SLOT_SW1, 1, "NEXT", force);
        put_text(s, SLOT_SW2, 0, c, force);        put_text(s, SLOT_SW2, 1, "GO", force);
        set_led(s, SLOT_SW1, LV2_HMI_LED_Colour_Blue, 1);
        set_led(s, SLOT_SW2, LV2_HMI_LED_Colour_Green, 0);
    } else {
        if (!drawn) {
            snprintf(a, sizeof a, "IN %d", s->in_sel + 1);
            put_text(s, SLOT_SW1, 0, "INPUT", force); put_text(s, SLOT_SW1, 1, a, force);
            put_text(s, SLOT_SW2, 0, "EQ", force);
            put_text(s, SLOT_SW2, 1, s->bypass ? "OFF" : "ON", force);
        }
        set_led(s, SLOT_SW1, LV2_HMI_LED_Colour_Blue, 0);
        set_led(s, SLOT_SW2, s->bypass ? LV2_HMI_LED_Colour_Red : LV2_HMI_LED_Colour_Green, 0);
    }
    send_leds(s, force);

    /* encoders: hidden under the widget when it is on show, so only then
       is their text worth the budget */
    if (__atomic_load_n(&s->cw.handle, __ATOMIC_ACQUIRE)) return;
    readings(s, a, b, c, sizeof a);
    if (s->editing) {
        snprintf(a, sizeof a, "NAME %d", s->mem + 1);
        put_text(s, SLOT_ENC1, 0, a, force);
        snprintf(b, sizeof b, "%s", s->edit_name);
        put_text(s, SLOT_ENC2, 0, "CURSOR", force);
        if (s->cursor == CURSOR_OK) snprintf(c, sizeof c, "OK");
        else if (s->cursor == CURSOR_CANCEL) snprintf(c, sizeof c, "CANCEL");
        else snprintf(c, sizeof c, "%d/%d", s->cursor + 1, NAME_LEN);
        put_text(s, SLOT_ENC2, 1, c, force);
        put_text(s, SLOT_ENC3, 0, s->cursor < NAME_LEN ? "LETTER" : "TURN", force);
        put_text(s, SLOT_ENC3, 1, s->cursor == CURSOR_OK ? "= OK" : s->cursor == CURSOR_CANCEL ? "= CANCEL" : b, force);
        return;
    }
    put_text(s, SLOT_ENC1, 0, a, force);
    snprintf(a, sizeof a, "%d/%d", s->pos + 1, N_POS);
    put_text(s, SLOT_ENC1, 1, a, force);
    put_indic(s, SLOT_ENC1, (float)s->pos / (float)(N_POS - 1), force);
    if (s->pos < N_BANDS) {
        put_text(s, SLOT_ENC2, 0, "GAIN", force); put_text(s, SLOT_ENC2, 1, b, force);
        put_indic(s, SLOT_ENC2, (s->live[s->in_sel].gain_db[s->pos] - GAIN_MIN) / (GAIN_MAX - GAIN_MIN), force);
        put_text(s, SLOT_ENC3, 0, "WIDTH", force); put_text(s, SLOT_ENC3, 1, c, force);
    } else {
        put_text(s, SLOT_ENC2, 0, "VALUE", force); put_text(s, SLOT_ENC2, 1, c, force);
        put_text(s, SLOT_ENC3, 0, page_third(s), force);
        put_text(s, SLOT_ENC3, 1, "", force);
    }
}

/* ------------------------------------------------------------- widget -- */

static void draw_widget(Eq* s)
{
    ALABS_HMI_Widget wh = __atomic_load_n(&s->cw.handle, __ATOMIC_ACQUIRE);
    if (!wh || !s->wdraw || s->wdraw->size < ALABS_HMI_WIDGETDRAW_SIZE_BASE) return;
    if (s->ms < s->cw.next_ms) return;
    s->cw.next_ms = s->ms + CW_PERIOD_MS;
    if (s->cw.axis_w != (int)s->cw.w) cw_build_axis(&s->cw, s->sr);

    if (s->cw.full) es_render(s);
    else if (s->editing) {
        char l[24];
        snprintf(l, sizeof l, "NAME MEM %d", (s->mem & 7) + 1);
        cw_render_name(&s->cw, l, s->cursor == CURSOR_OK ? "> OK" : s->cursor == CURSOR_CANCEL ? "> CANCEL" : "SW1 OK",
                       s->edit_name, NAME_LEN, s->cursor);    /* on OK or CANCEL no letter is underlined */
    } else {
        char l[24], m[24], r[24];
        readings(s, l, m, r, sizeof l);
        cw_render(&s->cw, s->filt[s->in_sel], (s->pos < N_BANDS) ? s->pos : -1,
                  s->bypass, l, m, r);
    }
    if (cw_flush(&s->cw, wh, s->wdraw, &s->tokens, s->cw.virgin)) s->cw.sends++;
    s->cw.virgin = 0;
}

/* --------------------------------------------------------------- LV2 core -- */

static LV2_Handle instantiate(const LV2_Descriptor* d, double rate,
                              const char* bundle, const LV2_Feature* const* features)
{
    (void)d;
    Eq* s = (Eq*)calloc(1, sizeof(Eq));
    if (!s) return NULL;
    s->sr = (rate > 1.0) ? rate : 48000.0;
    for (int i = 0; i < PORT_COUNT; ++i) { s->p[i] = &s->neutral_in; s->o[i] = &s->neutral_out; }

    if (features)
        for (int i = 0; features[i]; ++i) {
            if (!strcmp(features[i]->URI, LV2_HMI__WidgetControl))
                s->hmi = (const LV2_HMI_WidgetControl*)features[i]->data;
            else if (!strcmp(features[i]->URI, ALABS_HMI__WidgetDraw))
                s->wdraw = (const ALABS_HMI_WidgetDraw*)features[i]->data;
            else if (!strcmp(features[i]->URI, LV2_WORKER__schedule))
                s->sched = (LV2_Worker_Schedule*)features[i]->data;
            else if (!strcmp(features[i]->URI, LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI))
                s->portreq = (const LV2_ControlInputPort_Change_Request*)features[i]->data;
        }

    choose_mem_path(s, bundle);
    store_defaults(&s->store);
    s->disk_loaded = store_from_disk(s);
    if (!s->disk_loaded && !EQ_FEET) {            /* a first start: EQ10S's memories, if it has any, as a start */
        char own[sizeof s->mem_path], *at;
        memcpy(own, s->mem_path, sizeof own);
        at = strstr(s->mem_path, EQ_ID "-memories.bin");
        if (at && strlen(s->mem_path) - strlen(EQ_ID) + 5 < sizeof s->mem_path) {
            strcpy(at, "eq10s-memories.bin");
            (void)store_from_disk(s);             /* read only: what is saved goes to our own file */
        }
        memcpy(s->mem_path, own, sizeof own);
    }

    {   /* MY REF: beside the memories */
        const char* at = strstr(s->mem_path, "-memories.bin");
        if (at) {
            snprintf(s->ref_path, sizeof s->ref_path, "%.*s-ref.bin", (int)(at - s->mem_path), s->mem_path);
            s->ref.magic = REF_MAGIC;
            ref_from_disk(s);
        }
    }

    for (int b = 0; b < N_BANDS; ++b) {
        s->usable[b] = (band_freq[b] < 0.45f * (float)s->sr);
        sincos_pos(2.f * PI_F * band_freq[b] / (float)s->sr, &s->sinw[b], &s->cosw[b]);
    }
    for (int i = 0; i < N_IN; ++i) s->live[i] = s->store.mem[0];
    retune_all(s);

    for (int k = 0; k < 3; ++k) s->enc[k].notch = NOTCH_GUESS;
    for (int k = 0; k < 2; ++k) { s->led_sent_colour[k] = -1; s->led_sent_blink[k] = -1; }
    for (int k = 0; k < N_ADDR; ++k) s->sent_indic[k] = -1.f;
    s->tokens = MAX_TOKENS;
    s->volume_lin = 1.f;
    s->first = 1;
    return (LV2_Handle)s;
}

static void connect_port(LV2_Handle h, uint32_t port, void* data)
{
    Eq* s = (Eq*)h;
    if (port >= PORT_COUNT) return;
    switch (port) {
    case PORT_IN1:  s->ain[0]  = (const float*)data; break;
    case PORT_OUT1: s->aout[0] = (float*)data; break;
    case PORT_IN2:  s->ain[1]  = (const float*)data; break;
    case PORT_OUT2: s->aout[1] = (float*)data; break;
    case PORT_CUR_BAND: case PORT_CUR_GAIN: case PORT_CUR_Q:
    case PORT_W_STATE:  case PORT_W_SENDS:
        s->o[port] = data ? (float*)data : &s->neutral_out; break;
    default:
        s->p[port] = data ? (const float*)data : &s->neutral_in; break;
    }
}

static void activate(LV2_Handle h)
{
    Eq* s = (Eq*)h;
    for (int i = 0; i < N_IN; ++i)
        for (int b = 0; b < N_BANDS; ++b) { s->filt[i][b].z1 = 0.f; s->filt[i][b].z2 = 0.f; }
}

static void first_run(Eq* s)
{
    /* the host's ports are the truth on arrival */
    for (int i = 0; i < N_IN; ++i)
        for (int b = 0; b < N_BANDS; ++b) {
            s->m_g[i][b].shadow = s->live[i].gain_db[b] =
                clampf(*s->p[PORT_OF_GAIN_IN(i, b)], GAIN_MIN, GAIN_MAX);
            s->m_q[i][b].shadow = s->live[i].q[b] =
                clampf(*s->p[PORT_OF_Q_IN(i, b)], Q_MIN, Q_MAX);
        }
    s->m_vol.shadow = s->volume_db = clampf(*s->p[PORT_VOLUME], VOL_MIN, VOL_MAX);
    s->volume_lin = db_to_lin(s->volume_db);
    s->m_in.shadow = (float)(s->in_sel = (*s->p[PORT_INPUT] > 0.5f));
    s->m_link.shadow = (float)(s->link = (*s->p[PORT_LINK] > 0.5f));
    s->m_bypass.shadow = (float)(s->bypass = (*s->p[PORT_BYPASS] > 0.5f));
    s->mem = (int)clampf(*s->p[PORT_MEMORY] + 0.5f, 0.f, (float)(N_MEM - 1));
    s->m_mem.shadow = (float)s->mem;
    s->prev_store = *s->p[PORT_STORE];
    retune_all(s);
    (void)enc_read(s, 0, *s->p[PORT_ENC1]);
    (void)enc_read(s, 1, *s->p[PORT_ENC2]);
    (void)enc_read(s, 2, *s->p[PORT_ENC3]);
    (void)sw1_read(s, *s->p[PORT_SW1]);
    (void)sw_read(s, 1, *s->p[PORT_SW2]);
}

static void run(LV2_Handle h, uint32_t nframes)
{
    Eq* s = (Eq*)h;
    s->frames += nframes;
    const double now = (double)s->frames * 1000.0 / s->sr;
    s->tokens += (now - s->ms) * (BUDGET_RATE / 1000.0);
    if (s->tokens > MAX_TOKENS) s->tokens = MAX_TOKENS;
    s->ms = now;

    if (s->first) { s->first = 0; first_run(s); refresh_hmi(s, 1); }

    int changed = adopt_ports(s);
    if (s->push_all) { s->push_all = 0; all_to_ports(s); }

    /* the web page: memory recall and store */
    {
        float v;
        const float m = (float)(int)clampf(*s->p[PORT_MEMORY] + 0.5f, 0.f, (float)(N_MEM - 1));
        if (adopt(s, m, &s->m_mem, &v)) {
            s->mem = (int)v;
            apply_curve(s, &s->store.mem[s->mem]);
            changed = 1;
        }
    }
    {
        const float st = *s->p[PORT_STORE];
        if (st > 0.5f && s->prev_store <= 0.5f) {
            store_memory(s);
            s->m_store.shadow = st;                    /* the web page's button comes back by itself */
            push(s, PORT_STORE, 0.f, &s->m_store);
            changed = 1;
        }
        s->prev_store = st;
    }
    /* the web page: a factory curve for one input. The port is a button: taken, it goes back to "-" */
    for (int i = 0; i < N_IN; ++i) {
        float v = *s->p[PORT_FACT1 + i];
        v = (v < -0.5f) ? 0.f : (float)(int)(v + 0.5f > (float)N_FACTORY ? (float)N_FACTORY : v + 0.5f);
        if (adopt(s, v, &s->m_fact[i], &v) && v >= 1.f) {
            Curve c; factory_curve((int)v - 1, &c);
            apply_curve_to(s, i, &c);
            push(s, (uint32_t)(PORT_FACT1 + i), 0.f, &s->m_fact[i]);
            changed = 1;
        }
    }

    /* the five controls */
    changed |= on_enc1(s, enc_read(s, 0, *s->p[PORT_ENC1]));
    changed |= on_enc2(s, enc_read(s, 1, *s->p[PORT_ENC2]));
    changed |= on_enc3(s, enc_read(s, 2, *s->p[PORT_ENC3]));
    changed |= on_sw1(s, sw1_read(s, *s->p[PORT_SW1]));
    changed |= on_sw2(s, sw_read(s, 1, *s->p[PORT_SW2]));
    if (s->flash && s->ms >= s->flash_until) { s->flash = FLASH_NONE; changed = 1; }

    /* the screen */
    int force = 0;
    if (s->ms - s->last_text_fresh >= MS_TEXT_FRESH) { s->last_text_fresh = s->ms; force = 1; }
    if (s->addr_dirty) { s->addr_dirty = 0; changed = 1; }
    if (changed || force) refresh_hmi(s, force);
    es_name_ports(s);
    draw_widget(s);

    /* LEARN listens to the input, before the EQ */
    if (s->learn.stage == LEARN_LISTEN && s->ain[s->learn.in]) {
        if (learn_feed(&s->learn, s->ain[s->learn.in], nframes, s->sr, s->usable) >= LEARN_S) learn_done(s);
    }

    /* audio */
    for (int ch = 0; ch < N_IN; ++ch) {
        const float* in  = s->ain[ch];
        float*       out = s->aout[ch];
        if (!in || !out) continue;
        if (s->bypass) {
            if (out != in) memcpy(out, in, sizeof(float) * nframes);
            continue;
        }
        const float g = s->volume_lin;
        for (uint32_t i = 0; i < nframes; ++i) {
            float v = in[i];
            for (int b = 0; b < N_BANDS; ++b)
                if (s->filt[ch][b].active) v = biquad_run(&s->filt[ch][b], v);
            out[i] = softclip(v * g);
        }
    }

    *s->o[PORT_CUR_BAND] = (float)s->pos;
    *s->o[PORT_CUR_GAIN] = (s->pos < N_BANDS) ? s->live[s->in_sel].gain_db[s->pos] : 0.f;
    *s->o[PORT_CUR_Q]    = (s->pos < N_BANDS) ? s->live[s->in_sel].q[s->pos] : 1.4f;
    {
        const ALABS_HMI_Widget wh = __atomic_load_n(&s->cw.handle, __ATOMIC_ACQUIRE);
        *s->o[PORT_W_STATE] = (float)(s->cw.sends ? 3 : wh ? 2 : s->wdraw ? 1 : 0);
        *s->o[PORT_W_SENDS] = (float)(s->cw.sends % 1000000u);
    }
}

static void deactivate(LV2_Handle h) { (void)h; }
static void cleanup(LV2_Handle h) { free(h); }

/* ------------------------------------------------------------------ state -- */
/* The pedalboard carries the memories and their names too. On restore the
   file on /data wins when there is one: it holds what was stored on stage,
   which is newer than any pedalboard save. */

static LV2_URID_Map* find_map(const LV2_Feature* const* features)
{
    if (features)
        for (int i = 0; features[i]; ++i)
            if (!strcmp(features[i]->URI, LV2_URID__map)) return (LV2_URID_Map*)features[i]->data;
    return NULL;
}

static LV2_State_Status state_save(LV2_Handle h, LV2_State_Store_Function store_fn,
                                   LV2_State_Handle handle, uint32_t flags,
                                   const LV2_Feature* const* features)
{
    Eq* s = (Eq*)h;
    (void)flags;
    LV2_URID_Map* map = find_map(features);
    if (!map) return LV2_STATE_ERR_NO_FEATURE;
    return store_fn(handle, map->map(map->handle, STATE_KEY), &s->store, sizeof s->store,
                    map->map(map->handle, LV2_ATOM__Chunk),
                    LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
}

static LV2_State_Status state_restore(LV2_Handle h, LV2_State_Retrieve_Function retrieve,
                                      LV2_State_Handle handle, uint32_t flags,
                                      const LV2_Feature* const* features)
{
    Eq* s = (Eq*)h;
    (void)flags;
    LV2_URID_Map* map = find_map(features);
    if (!map) return LV2_STATE_ERR_NO_FEATURE;
    size_t size = 0; uint32_t type = 0, fl = 0;
    const void* body = retrieve(handle, map->map(map->handle, STATE_KEY), &size, &type, &fl);
    if (!body || size != sizeof(Store)) return LV2_STATE_ERR_NO_PROPERTY;
    if (s->disk_loaded) return LV2_STATE_SUCCESS;       /* the file is newer */
    Store tmp;
    memcpy(&tmp, body, sizeof tmp);
    if (!store_valid(&tmp)) return LV2_STATE_ERR_BAD_TYPE;
    s->store = tmp;
    return LV2_STATE_SUCCESS;
}

static const LV2_State_Interface  state_iface  = { state_save, state_restore };
static const LV2_Worker_Interface worker_iface = { work, work_response, NULL };

/* --------------------------------------------------------- HMI interface -- */

static void hmi_addressed(LV2_Handle h, uint32_t index, LV2_HMI_Addressing addressing,
                          const LV2_HMI_AddressingInfo* info)
{
    Eq* s = (Eq*)h;
    const int k = addr_slot(index);
    if (k < 0) return;
    s->addr[k].a = addressing;
    s->addr[k].caps = info ? (uint32_t)info->caps : 0u;
    s->addr[k].valid = 1;
    /* the size of a detent, if the host says how many steps the knob has */
    if (k >= SLOT_ENC1 && info && info->steps > 1) {
        const float range = (info->max > info->min) ? info->max - info->min : ENC_MAX;
        const float n = range / (float)(info->steps - 1);
        if (n >= NOTCH_FLOOR) s->enc[k - SLOT_ENC1].notch = n;
    }
    for (int w = 0; w < 3; ++w) s->txt[k][w][0] = '\0';
    s->sent_indic[k] = -1.f;
    if (k < 2) { s->led_sent_colour[k] = -1; s->led_sent_blink[k] = -1; }
    s->addr_dirty = 1;
}

static void hmi_unaddressed(LV2_Handle h, uint32_t index)
{
    Eq* s = (Eq*)h;
    const int k = addr_slot(index);
    if (k < 0) return;
    s->addr[k].valid = 0;
    s->addr[k].a = NULL;
}

static const LV2_HMI_PluginNotification hmi_notif = { hmi_addressed, hmi_unaddressed };

/* ------------------------------------------------------------- widgets -- */

static void widget_shown(LV2_Handle h, const char* symbol,
                         ALABS_HMI_Widget widget, const ALABS_HMI_WidgetArea* area)
{
    Eq* s = (Eq*)h;
    int full;
    if (!symbol) return;
    if (!strcmp(symbol, CW_SYMBOL)) full = 0;
    else if (!strcmp(symbol, CW_SYMBOL_FULL)) full = 1;
    else return;
    if (!area) return;
    if (area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof area->pixelFormat
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    cw_shown(&s->cw, widget, area, full);
    __atomic_store_n(&s->tag.fresh, 1, __ATOMIC_RELEASE);     /* the page appears: its name comes up */
    s->tag.last_ms = 0.0;
}

static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget widget)
{
    Eq* s = (Eq*)h;
    cw_hidden(&s->cw, widget);
    /* the encoders are uncovered: their text has to go out again */
    for (int k = SLOT_ENC1; k <= SLOT_ENC3; ++k) {
        for (int w = 0; w < 3; ++w) s->txt[k][w][0] = '\0';
        s->sent_indic[k] = -1.f;
    }
}

static const ALABS_HMI_WidgetNotification widget_notif = {
    sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden
};

static const void* extension_data(const char* uri)
{
    if (!strcmp(uri, LV2_STATE__interface))          return &state_iface;
    if (!strcmp(uri, LV2_WORKER__interface))         return &worker_iface;
    if (!strcmp(uri, LV2_HMI__PluginNotification))   return &hmi_notif;
    if (!strcmp(uri, ALABS_HMI__WidgetNotification)) return &widget_notif;
    return NULL;
}

static const LV2_Descriptor descriptor = {
    PLUGIN_URI, instantiate, connect_port, activate, run, deactivate, cleanup, extension_data
};

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t index)
{
    return (index == 0) ? &descriptor : NULL;
}

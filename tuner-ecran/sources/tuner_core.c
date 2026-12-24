/* tuner_core.c - see tuner_core.h */

#include "tuner_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ */
/* Tunables                                                            */
/* ------------------------------------------------------------------ */

#define DEC_RATE_TARGET 12000.0 /* decimated analysis rate, Hz          */
/* The comparison window is ADAPTIVE: a fixed number of samples means a
 * high string gets far more cycles than it needs (slow, smeared by its
 * own decay) while a low one barely gets five (jittery). A fixed number
 * of CYCLES gives both what they need. */
#define YIN_CYCLES      6
#define YIN_WMIN        224
#define YIN_WFIRST      560     /* two cycles of the lowest string, no more */
#define YIN_WMAX        1024
#define YIN_W           YIN_WMAX
#define YIN_TAUMAX      220     /* lowest detectable pitch ~ 55 Hz      */
#define YIN_SCRATCH     (YIN_W + YIN_TAUMAX)
#define RING_LEN        2048    /* power of two, >= YIN_SCRATCH         */
#define REFINE_SPAN     640     /* refinement lag, decimated samples    */
#define REFINE_W        320     /* refinement window                    */
#define REFINE_NEED     (REFINE_SPAN + 8 + REFINE_W)
#define MEDIAN_N        5       /* outlier killer on successive readings*/
#define HOP             512     /* coarse stage every ~43 ms: it only names the note now, the strobe does the measuring */
#define YIN_THRESHOLD   0.15f
#define YIN_REJECT      0.55f   /* above this the estimate is dropped   */

#define GATE_RMS        0.0004f /* silence gate on the decimated signal */
#define HP_HZ           70.0    /* below the low E: kills body boom and thump */
#define CLARITY_MAX     0.40f   /* reject a frame the algorithm is unsure of  */
#define TRACK_RATIO     1.1892f /* 2^(3/12): lock range around the tracked note */
#define ONSET_RISE      3.0f    /* energy jump that means a string was plucked  */
#define ONSET_OPEN_MS   150     /* full search while the window fills with it   */
#define LOCK_MISS_MAX   14      /* safety valve: give up on a lock that fails   */
#define PHANTOM_FRAC    0.07f   /* AMPLITUDE fraction a real fundamental carries */
#define PITCH_HOLD_MS   450     /* bridge the fast decay of thin strings */
#define DISPLAY_MS      50      /* tuner display refresh cap, 20 Hz     */
#define CACHE_FLUSH_MS  3000    /* forget the label cache, rarely: each   */
                                /* resend of identical text repaints      */
#define POPUP_MS        1300    /* how long the screen stays frozen for one */
#define MODE_MS         1000    /* held this long: the release changes mode  */
#define CANCEL_MS       2500    /* held past this: the release does nothing  */
#define LATCH_MS        4000    /* longer than any real press: it is latching*/

/* Strobe stage. The coarse stage says WHICH note; this one says how far
 * off, by heterodyning the signal down to the target frequency and
 * watching how fast the residual phase turns. That is what a mechanical
 * strobe tuner does with a spinning wheel and a flashing lamp, and it is
 * both finer and steadier than reading a period, because it measures a
 * DRIFT over time rather than a length once. */
#define STROBE_LP_HZ    18.0    /* half width of the band around the note   */
#define STROBE_POLES    4
#define STROBE_TC_MS    70.0   /* smoothing of the measured drift          */
#define STROBE_MIN_MAG  2.0e-7f /* in band energy below which we do not trust*/
#define FLASH_MS        1200    /* how long a change stays named on the label*/
#define FADE_MS         12.0f

#define ENC_LABEL_LEN   8       /* encoder title and value width, measured  */
#define ENC_UNIT_LEN    7       /* encoder unit width, measured             */

#define IN_TUNE_CENTS   4.0f
#define LEVEL2_CENTS    12.0f
#define LEVEL3_CENTS    30.0f
/* Going up a level takes more than coming back down: the display then
 * holds still instead of flickering on a boundary. */
#define HYST_1          1.5f
#define HYST_2          3.0f
#define HYST_3          6.0f
#define NOTE_HYST       0.62f   /* semitones, keeps the letter from flipping */

/* Standard tuning, MIDI note numbers, low to high. */
static const int   kTargetMidi[6] = { 40, 45, 50, 55, 59, 64 };

/* 2^(k/12), so a note frequency needs no exponential: a table lookup and
 * a few halvings or doublings. */
static const float kSemitone[12] = {
    1.000000000f, 1.059463094f, 1.122462048f, 1.189207115f,
    1.259921050f, 1.334839854f, 1.414213562f, 1.498307077f,
    1.587401052f, 1.681792831f, 1.781797436f, 1.887748625f
};

static float note_frequency(float ref_a, int midi)
{
    /* A4 = midi 69 */
    int   n = midi - 69;
    int   oct = 0;
    float f;
    while (n < 0)   { n += 12; --oct; }
    while (n >= 12) { n -= 12; ++oct; }
    f = ref_a * kSemitone[n];
    while (oct > 0) { f *= 2.0f; --oct; }
    while (oct < 0) { f *= 0.5f; ++oct; }
    return f;
}
static const char* kNoteName[12]  = { "C", "C#", "D", "D#", "E", "F",
                                      "F#", "G", "G#", "A", "A#", "B" };

/* Characters whose presence in the firmware font is unknown.
 * Latin-1 bytes are included on purpose; if the panel is UTF-8 they will
 * simply render as garbage, which is itself the answer we are after. */
static const unsigned char kProbeChars[] = {
    '-', '=', '_', '<', '>', '+', '*', '.', ':', ';', '#', '/', '\\',
    '|', '^', '~', '!', '?', '\'', '"', '(', ')', '[', ']', '{', '}',
    '@', '$', '%', '&', ',', 0xB0, 0xC9, 0xE8, 0xE0, 0xE7
};
#define NPROBE_CHARS ((int)(sizeof(kProbeChars) / sizeof(kProbeChars[0])))

static const int kProbeRates[] = { 5, 10, 15, 20, 25, 30, 40, 50, 60, 80, 100 };
#define NPROBE_RATES ((int)(sizeof(kProbeRates) / sizeof(kProbeRates[0])))

/* ------------------------------------------------------------------ */
/* Self-contained math                                                 */
/*                                                                     */
/* The Dwarf firmware ships an older glibc than the cross compiler here.*/
/* Linking against libm pulled in pow@GLIBC_2.29 and log2f@GLIBC_2.27, */
/* which the machine cannot resolve: the plugin loaded fine as a file   */
/* but failed to instantiate. Everything below keeps the binary on      */
/* GLIBC_2.17 symbols only, with no libm dependency.                    */
/* ------------------------------------------------------------------ */

/* log2 through 2*atanh(z)/ln2 after exponent extraction. With the
 * mantissa folded into [0.707, 1.414) we get |z| <= 0.172, so six terms
 * are far below single precision. */
static float t_log2f(float x)
{
    union { float f; uint32_t i; } u;
    int    e;
    double m, z, z2, s;

    if (!(x > 0.0f)) return -1000.0f;
    u.f = x;
    e   = (int)((u.i >> 23) & 0xFFu) - 127;
    u.i = (u.i & 0x007FFFFFu) | 0x3F800000u;
    m   = (double)u.f;
    if (m > 1.4142135623730951) { m *= 0.5; ++e; }

    z  = (m - 1.0) / (m + 1.0);
    z2 = z * z;
    s  = z * (1.0 + z2 * (1.0 / 3.0 + z2 * (1.0 / 5.0 + z2 * (1.0 / 7.0
             + z2 * (1.0 / 9.0 + z2 * (1.0 / 11.0))))));
    return (float)((double)e + s * (2.0 / 0.6931471805599453));
}

/* sine and cosine, used twice at instantiate for the filter coefficients */
static void t_sincos(double x, double* sn, double* cs)
{
    static const double HALF_PI = 1.5707963267948966;
    int    quad;
    double t, s, c, x2;

    if (x < 0.0) { t_sincos(-x, &s, &c); *sn = -s; *cs = c; return; }
    quad = (int)(x / HALF_PI);
    t    = x - (double)quad * HALF_PI;
    quad &= 3;
    x2 = t * t;
    s = t * (1.0 + x2 * (-1.0 / 6.0 + x2 * (1.0 / 120.0 + x2 * (-1.0 / 5040.0
            + x2 * (1.0 / 362880.0 + x2 * (-1.0 / 39916800.0))))));
    c = 1.0 + x2 * (-0.5 + x2 * (1.0 / 24.0 + x2 * (-1.0 / 720.0
            + x2 * (1.0 / 40320.0 + x2 * (-1.0 / 3628800.0)))));
    switch (quad) {
    case 0:  *sn = s;  *cs = c;  break;
    case 1:  *sn = c;  *cs = -s; break;
    case 2:  *sn = -s; *cs = -c; break;
    default: *sn = -c; *cs = s;  break;
    }
}

/* ------------------------------------------------------------------ */
/* Biquad                                                              */
/* ------------------------------------------------------------------ */

typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} Biquad;

static void biquad_lowpass(Biquad* f, double fc, double fs, double q)
{
    double w0, cs, sn, alpha, a0;
    if (fc > fs * 0.45) fc = fs * 0.45;
    w0 = 2.0 * M_PI * fc / fs;
    t_sincos(w0, &sn, &cs);
    alpha = sn / (2.0 * q);
    a0    = 1.0 + alpha;
    f->b0 = (float)(((1.0 - cs) * 0.5) / a0);
    f->b1 = (float)((1.0 - cs) / a0);
    f->b2 = f->b0;
    f->a1 = (float)((-2.0 * cs) / a0);
    f->a2 = (float)((1.0 - alpha) / a0);
    f->z1 = f->z2 = 0.0f;
}

static inline float biquad_tick(Biquad* f, float x)
{
    float y = f->b0 * x + f->z1;
    f->z1   = f->b1 * x - f->a1 * y + f->z2;
    f->z2   = f->b2 * x - f->a2 * y;
    /* kill denormals rather than let them eat the audio thread */
    if (fabsf(f->z1) < 1e-18f) f->z1 = 0.0f;
    if (fabsf(f->z2) < 1e-18f) f->z2 = 0.0f;
    return y;
}

static void biquad_highpass(Biquad* f, double fc, double fs, double q)
{
    double w0, cs, sn, alpha, a0;
    if (fc > fs * 0.45) fc = fs * 0.45;
    w0 = 2.0 * M_PI * fc / fs;
    t_sincos(w0, &sn, &cs);
    alpha = sn / (2.0 * q);
    a0    = 1.0 + alpha;
    f->b0 = (float)(((1.0 + cs) * 0.5) / a0);
    f->b1 = (float)(-(1.0 + cs) / a0);
    f->b2 = f->b0;
    f->a1 = (float)((-2.0 * cs) / a0);
    f->a2 = (float)((1.0 - alpha) / a0);
    f->z1 = f->z2 = 0.0f;
}

/* ------------------------------------------------------------------ */
/* Strobe stage                                                        */
/* ------------------------------------------------------------------ */

struct TunerCore;
static void strobe_retune(struct TunerCore* t, float f0, float coarse);

/* One string of the six-string mode: the strobe stage again, pointed at a
 * note known in advance (standard tuning), with a band just wide enough
 * for +/-60 cents so the neighbouring strings stay out. */
#define POLY_POLES   4
#define POLY_ENTER   5.0f    /* cents: in tune below this...            */
#define POLY_LEAVE   7.5f    /* ...and out of tune again above this     */
#define POLY_REL_MAG 0.02f   /* a string counts if it carries this much of the loudest */
#define POLY_HARM2   0.02f   /* same, on the octave channels (6th and 8th harmonics) */
#define POLY_HARM    0.15f   /* power a low string's harmonic may put on a high string */
#define POLY_MISS    6       /* readings (~260 ms) before a string is dropped */
typedef struct {
    float f0, re, im, cs, sn, a;
    int   norm;
    float i[POLY_POLES], q[POLY_POLES];
    float pi, pq, ph, mag;
    int   cnt;
    float cents;
    int   have, ok, miss;
} PolyCh;

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

struct TunerCore {
    double sample_rate;
    double dec_rate;
    int    decim;
    int    decim_count;
    int    tau_min;

    Biquad hp1, hp2, lp1, lp2;

    float    ring[RING_LEN];
    int      ring_w;
    int      hop_count;
    int      filled;
    int      analysis_due;
    int      analysis_ran;

    float scratch[YIN_SCRATCH];
    /* The difference function is spread over several blocks (v20): mod-ui
     * shows the WORST block, and the whole of it in one block of 128 was
     * the 73 % peak. job 0 = idle, 1 = slicing d[], 2 = finish next block. */
    int   job;
    int   job_tau;
    int   job_W;
    float job_lo, job_hi;
    float d[YIN_TAUMAX + 1];
    float cmnd[YIN_TAUMAX + 1];

    /* musical state */
    int   mode_auto;       /* 1 = chromatic, 0 = string by string */
    int   mode_poly;       /* 1 = all six strings at once (mode_auto stays 1) */
    PolyCh poly[8];        /* 6 strings + the octave of the B and of the high E */
    int    poly_show;      /* AUTO: several strings ring, show the six bars */
    int    poly_many, poly_few;
    float  poly_ref;       /* the A the six channels were tuned for */
    int    poly_count;     /* decimated samples since the last reading */
    int    poly_settle;
    int    poly_any;       /* at least one string heard */
    int    poly_all_ok;    /* every heard string is in tune */
    float  poly_worst;     /* cents of the string furthest off */
    int   target;          /* 0..5 in string mode */
    float freq;            /* last accepted frequency, 0 if none */
    uint64_t pitch_seen_ms; /* when a pitch was last measured */

    float med_buf[MEDIAN_N];
    int   med_w, med_n;
    float midi_smooth;
    int   have_smooth;
    float prev_ref_midi;
    int   have_ref;
    int   disp_level;      /* -3..3, signed, with hysteresis */
    float lock_tau;        /* period we are currently tracking, 0 if none */

    /* strobe stage */
    float st_f0;           /* the note we are heterodyning against, Hz */
    float st_re, st_im;    /* the local oscillator, kept by rotation */
    float st_cos, st_sin;  /* its per sample rotation */
    int   st_norm;         /* countdown to renormalising the oscillator */
    float st_i[STROBE_POLES], st_q[STROBE_POLES];
    float st_lp_a;
    float st_pi, st_pq;    /* previous baseband sample */
    float st_phase_acc;    /* phase turned since the last reading */
    float st_mag_acc;
    int   st_count;
    float st_df;           /* the drift, smoothed, Hz */
    int   st_have;
    int   st_settle;
    float hop_acc;         /* energy of the hop being filled */
    float hop_prev;        /* energy of the previous one, for onset detection */
    uint64_t full_until_ms;/* search wide until then: a string was just plucked */
    uint64_t quiet_until_ms;/* no verdict until the window holds only the new note */
    int   lock_miss;
    float cents;
    int   have_pitch;
    int   note_index;      /* 0..11 */

    /* transport */
    int   muted;
    float gain, gain_target;
    float fade_step;

    /* footswitch */
    int      pressed;
    uint64_t press_start_ms;
    int      gesture_consumed;
    int      hint_level;    /* what the release will do, shown while held */
    int      latching;      /* the switch was assigned as a toggle, not momentary */
    int      mute_on;       /* is the mute allowed to cut the sound at all */
    char     flash[ENC_LABEL_LEN + 1];  /* names a change for a moment */
    uint64_t flash_until_ms;

    /* clock */
    uint64_t frames;
    uint64_t now_ms;

    /* input selection */
    int   source;              /* 0 = in 1, 1 = in 2, 2 = both summed */
    float prev_source_ctl;
    float prev_sel_ctl;
    int   have_prev_ctl;

    /* display */
    TunerUI  ui;
    char     label[TUNER_SURF_COUNT][ENC_LABEL_LEN + 1];
    char     shown[TUNER_SURF_COUNT][ENC_LABEL_LEN + 1];
    char     value[TUNER_SURF_COUNT][ENC_LABEL_LEN + 1];
    char     value_shown[TUNER_SURF_COUNT][ENC_LABEL_LEN + 1];
    char     unit[TUNER_SURF_COUNT][ENC_UNIT_LEN + 1];
    char     unit_shown[TUNER_SURF_COUNT][ENC_UNIT_LEN + 1];
    int      ind_q, ind_q_shown;      /* indicator, quantised to avoid churn */
    int      rot;                     /* round robin over the quiet widgets */
    uint64_t popup_until_ms;          /* nothing reaches the screen until then */
    uint64_t land_at_ms;              /* announce where we landed, once */
    int      land_pending;
    float    prev_wheel_ctl;
    float    prev_mode_ctl, prev_cut_ctl;
    uint64_t last_push_ms;
    uint64_t last_flush_ms;
    TunerLed led;
    int      led_on, led_off;
    int      led_valid;
    int      led_force;
    uint32_t label_writes;

    /* probes */
    int      probe;
    int      probe_prev;
    int      style;
    int      look;             /* 0 arrows, 1 needle, 2 strobe, 3 numbers, 4 note */
    int      strobe_pos;       /* scroll position of the strobe look */
    uint64_t strobe_step_ms;
    int      pc_index;      /* charset probe */
    int      pr_index;      /* label rate probe */
    int      pr_pos;
    uint64_t pr_last_ms;
    uint32_t pt_last, pt_min, pt_max;
    int      pt_have;
    int      pt_reset_pending;
    uint64_t pt_cycle_ms;
    int      pt_cycle;
};

/* Point the local oscillator at a new note and forget the old phase. */
static void strobe_retune(TunerCore* t, float f0, float coarse)
{
    double sn, cs;
    int    i;

    t->st_f0 = f0;
    if (!(f0 > 1.0f)) { t->st_have = 0; return; }

    t_sincos(2.0 * M_PI * (double)f0 / t->dec_rate, &sn, &cs);
    t->st_cos = (float)cs;
    t->st_sin = (float)sn;
    t->st_re  = 1.0f;
    t->st_im  = 0.0f;
    t->st_norm = 1024;
    for (i = 0; i < STROBE_POLES; ++i) { t->st_i[i] = 0.0f; t->st_q[i] = 0.0f; }
    t->st_pi = 0.0f;
    t->st_pq = 0.0f;
    t->st_phase_acc = 0.0f;
    t->st_mag_acc = 0.0f;
    t->st_count = 0;
    /* Start from what the coarse stage already knows, so the strobe
     * refines an answer instead of converging from nothing. */
    t->st_df = (coarse > 1.0f) ? (coarse - f0) : 0.0f;
    t->st_have = (coarse > 1.0f);
    t->st_settle = 2;      /* let the band pass fill before believing it */
}

/* One decimated sample through the strobe: bring the signal down to
 * baseband against the local oscillator, keep only what sits inside a
 * narrow band around the note, and add up how far the residual phase
 * turned. Everything more than a few Hz away — a neighbouring string,
 * the body of the guitar — is gone before the measurement starts. */
static void strobe_feed(TunerCore* t, float x)
{
    float re, im, i0, q0, cross, dot;
    int   k;

    if (!(t->st_f0 > 1.0f)) return;

    /* advance the oscillator by rotation, renormalised now and then */
    re = t->st_re * t->st_cos - t->st_im * t->st_sin;
    im = t->st_re * t->st_sin + t->st_im * t->st_cos;
    if (--t->st_norm <= 0) {
        const float n = 1.5f - 0.5f * (re * re + im * im);
        re *= n; im *= n;
        t->st_norm = 1024;
    }
    t->st_re = re;
    t->st_im = im;

    /* multiply by the conjugate: the note lands on zero Hz */
    i0 = x * re;
    q0 = -x * im;

    for (k = 0; k < STROBE_POLES; ++k) {
        t->st_i[k] += t->st_lp_a * (i0 - t->st_i[k]);
        t->st_q[k] += t->st_lp_a * (q0 - t->st_q[k]);
        if (fabsf(t->st_i[k]) < 1e-20f) t->st_i[k] = 0.0f;
        if (fabsf(t->st_q[k]) < 1e-20f) t->st_q[k] = 0.0f;
        i0 = t->st_i[k];
        q0 = t->st_q[k];
    }

    /* angle between this baseband sample and the previous one; the angle
     * per sample is tiny, so the cross product over the squared
     * magnitude is the angle itself to well under a thousandth */
    cross = t->st_pi * q0 - t->st_pq * i0;
    dot   = t->st_pi * i0 + t->st_pq * q0;
    if (dot > 1e-24f) {
        t->st_phase_acc += cross / dot;
        t->st_mag_acc   += dot;
        ++t->st_count;
    }
    t->st_pi = i0;
    t->st_pq = q0;
}

/* Turn the accumulated phase into a drift in Hz. Returns 0 if the note
 * is not really there. */
static int strobe_read(TunerCore* t, float* df_out)
{
    float mean, df, a;

    if (t->st_count < 32) return 0;
    if (t->st_settle > 0) {
        --t->st_settle;
        t->st_phase_acc = 0.0f; t->st_mag_acc = 0.0f; t->st_count = 0;
        return 0;
    }
    mean = t->st_phase_acc / (float)t->st_count;
    if (t->st_mag_acc / (float)t->st_count < STROBE_MIN_MAG) {
        t->st_phase_acc = 0.0f; t->st_mag_acc = 0.0f; t->st_count = 0;
        t->st_have = 0;
        return 0;
    }
    df = (float)(mean * t->dec_rate / (2.0 * M_PI));
    t->st_phase_acc = 0.0f;
    t->st_mag_acc = 0.0f;
    t->st_count = 0;

    if (!t->st_have) { t->st_df = df; t->st_have = 1; }
    else {
        a = (float)(1000.0 / (STROBE_TC_MS * (t->dec_rate / (double)HOP)));
        if (a > 1.0f) a = 1.0f;
        t->st_df += a * (df - t->st_df);
    }
    *df_out = t->st_df;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Display helpers                                                     */
/*                                                                     */
/* Everything is written in CAPITALS with plain ASCII: the panel font   */
/* has no lower case and no accents. Every field is cached, so only a   */
/* real change reaches the screen — the serial link is the scarce       */
/* resource, not the processor.                                         */
/* ------------------------------------------------------------------ */

static void ui_label(TunerCore* t, int surf, const char* text)
{
    strncpy(t->label[surf], text, ENC_LABEL_LEN);
    t->label[surf][ENC_LABEL_LEN] = '\0';
}

static void ui_value(TunerCore* t, int surf, const char* text)
{
    strncpy(t->value[surf], text, ENC_LABEL_LEN);
    t->value[surf][ENC_LABEL_LEN] = '\0';
}

static void ui_unit(TunerCore* t, int surf, const char* text)
{
    strncpy(t->unit[surf], text, ENC_UNIT_LEN);
    t->unit[surf][ENC_UNIT_LEN] = '\0';
}

/* Returns the number of messages actually sent, so the caller can keep
 * the whole screen under its budget. */
static int push_surface(TunerCore* t, int surf)
{
    int sent = 0;

    if (strcmp(t->label[surf], t->shown[surf]) != 0) {
        strcpy(t->shown[surf], t->label[surf]);
        t->label_writes++;
        ++sent;
        if (t->ui.set_label) t->ui.set_label(t->ui.ctx, surf, t->label[surf]);
    }
    if (strcmp(t->value[surf], t->value_shown[surf]) != 0) {
        strcpy(t->value_shown[surf], t->value[surf]);
        ++sent;
        if (t->ui.set_value) t->ui.set_value(t->ui.ctx, surf, t->value[surf]);
    }
    if (strcmp(t->unit[surf], t->unit_shown[surf]) != 0) {
        strcpy(t->unit_shown[surf], t->unit[surf]);
        ++sent;
        if (t->ui.set_unit) t->ui.set_unit(t->ui.ctx, surf, t->unit[surf]);
    }
    return sent;
}

static int push_indicator(TunerCore* t)
{
    if (t->ind_q == t->ind_q_shown) return 0;
    t->ind_q_shown = t->ind_q;
    if (t->ui.set_indicator) {
        t->ui.set_indicator(t->ui.ctx, TUNER_SURF_SEL, (float)t->ind_q / 50.0f);
        t->ui.set_indicator(t->ui.ctx, TUNER_SURF_WHEEL, (float)t->ind_q / 50.0f);
    }
    return 1;
}

static void want_led(TunerCore* t, TunerLed c, int on_ms, int off_ms)
{
    if (t->led != c || t->led_on != on_ms || t->led_off != off_ms)
        t->led_valid = 0;
    t->led = c;
    t->led_on = on_ms;
    t->led_off = off_ms;
}

/* One LED write per pass at most, and never a periodic one: a re-send
 * restarts the blink phase. */
static void push_led(TunerCore* t)
{
    if (t->led_valid && !t->led_force) return;
    t->led_valid = 1;
    t->led_force = 0;
    if (t->ui.set_led)
        t->ui.set_led(t->ui.ctx, TUNER_SURF_MAIN, t->led, t->led_on, t->led_off);
}

static void led_changed(TunerCore* t) { t->led_valid = 0; }

/* No full screen messages any more: they were a poor fit for a tuner,
 * which writes to the display continuously and would have to freeze
 * itself to keep one readable. Kept as a stub so the display loop below
 * stays simple. */
static int screen_frozen(const TunerCore* t) { (void)t; return 0; }

static void forget_screen(TunerCore* t)
{
    int i;
    for (i = 0; i < TUNER_SURF_COUNT; ++i) {
        t->shown[i][0] = '\0';
        t->value_shown[i][0] = '\0';
        t->unit_shown[i][0] = '\0';
    }
    t->ind_q_shown = -1;
}

/* ------------------------------------------------------------------ */
/* YIN                                                                 */
/* ------------------------------------------------------------------ */

/* Energy at one frequency over the analysis window. Cheap enough to run
 * a handful of times per analysis, and it answers the one question the
 * difference function cannot: is there actually anything AT that pitch? */
static float goertzel_mag(const float* x, int n, double freq, double rate)
{
    double w, sn, cs, c, s0 = 0.0, s1 = 0.0, s2 = 0.0, m2;
    int    i;

    if (!(freq > 0.0) || freq >= rate * 0.5) return 0.0f;
    w = 2.0 * M_PI * freq / rate;
    t_sincos(w, &sn, &cs);
    c = 2.0 * cs;
    for (i = 0; i < n; ++i) {
        s0 = (double)x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    m2 = s1 * s1 + s2 * s2 - c * s1 * s2;
    if (m2 < 0.0) m2 = 0.0;
    return (float)m2;          /* squared magnitude is enough to compare */
}

/* Two strings ringing together have a common period: a high E over a
 * ringing B repeats at the rate of the E two octaves down, and the
 * difference function finds it, quite correctly. But that phantom
 * fundamental carries no energy at all. So: if nothing is playing at the
 * proposed pitch, climb to the harmonic that IS playing. */
static float reject_phantom(const TunerCore* t, float f0)
{
    float m[5], best = 0.0f;
    int   k, kbest = 1;

    for (k = 1; k <= 4; ++k) {
        const double fk = (double)f0 * k;
        m[k] = (fk < 1050.0)
             ? goertzel_mag(t->scratch, YIN_SCRATCH, fk, t->dec_rate)
             : 0.0f;
        if (m[k] > best) { best = m[k]; kbest = k; }
    }
    if (best <= 0.0f) return f0;

    /* the stored values are squared, so the amplitude fraction squares */
    for (k = 1; k <= 4; ++k) {
        if (m[k] >= PHANTOM_FRAC * PHANTOM_FRAC * best) return f0 * (float)k;
    }
    return f0 * (float)kbest;
}

/* Search the normalised difference function inside one lag window,
 * loosening the threshold in three steps. Returns -1 if nothing is found. */
static int yin_search(const float* cmnd, int lo_i, int hi_i, int tmax)
{
    static const float kThresh[3] = { 0.10f, 0.15f, 0.22f };
    int ti, tau;

    for (ti = 0; ti < 3; ++ti) {
        for (tau = lo_i; tau < hi_i; ++tau) {
            if (cmnd[tau] < kThresh[ti]) {
                while (tau + 1 <= tmax && cmnd[tau + 1] < cmnd[tau]) ++tau;
                return tau;
            }
        }
    }
    return -1;
}

/* A weak fundamental lets the difference function dip at two or three
 * times the true period, and at one and a half times it as well: every
 * even harmonic realigns there. That is how a high E reads as an A, a
 * fifth below. Whenever an equally good dip exists at a shorter period,
 * the shorter one is the real one. */
static int prefer_shorter(const float* cmnd, int best, int tau_min)
{
    static const float kDiv[3] = { 3.0f, 2.0f, 1.5f };
    int i, j, c0, c, k;

    for (i = 0; i < 3; ++i) {
        c0 = (int)((float)best / kDiv[i] + 0.5f);
        if (c0 - 2 < tau_min) continue;
        c = c0;
        for (j = c0 - 2; j <= c0 + 2; ++j)
            if (cmnd[j] < cmnd[c]) c = j;
        if (cmnd[c] < cmnd[best] * 1.10f) {
            /* the correction may itself be a multiple: fold again */
            for (k = 0; k < 2; ++k) {
                const int again = prefer_shorter(cmnd, c, tau_min);
                if (again == c) break;
                c = again;
            }
            return c;
        }
    }
    return best;
}

/* One slice of the difference function: lags [from, to). Four independent
 * accumulators let GCC vectorise the inner loop (NEON fmla on the Dwarf):
 * the single chain s += dd*dd could not be. */
static void yin_diff_slice(TunerCore* t, int W, int from, int to)
{
    const int   tmax = YIN_TAUMAX;
    const float* x   = t->scratch + (YIN_SCRATCH - (W + tmax));
    int tau, j;
    if (from < 1) from = 1;
    if (to > tmax + 1) to = tmax + 1;
    for (tau = from; tau < to; ++tau) {
        const float* p = x;
        const float* q = x + tau;
        float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
        const int W4 = W & ~3;
        for (j = 0; j < W4; j += 4) {
            const float d0 = p[j]     - q[j];
            const float d1 = p[j + 1] - q[j + 1];
            const float d2 = p[j + 2] - q[j + 2];
            const float d3 = p[j + 3] - q[j + 3];
            s0 += d0 * d0; s1 += d1 * d1; s2 += d2 * d2; s3 += d3 * d3;
        }
        for (; j < W; ++j) { const float dd = p[j] - q[j]; s0 += dd * dd; }
        t->d[tau] = (s0 + s1) + (s2 + s3);
    }
}

/* Everything after the difference function: normalisation, search,
 * interpolation. Needs d[1..tmax] complete. */
static float yin_finish(TunerCore* t, float lo, float hi, float* clarity)
{
    const int   tmax = YIN_TAUMAX;
    float* d    = t->d;
    float* cmnd = t->cmnd;
    int    tau, best, lo_i, hi_i;
    float  run, a, b, c, denom, shift, period;

    d[0] = 0.0f;

    run     = 0.0f;
    cmnd[0] = 1.0f;
    for (tau = 1; tau <= tmax; ++tau) {
        run += d[tau];
        cmnd[tau] = (run > 1e-20f) ? (d[tau] * (float)tau / run) : 1.0f;
    }

    /* Once a note is locked, the search stays around it: otherwise a
     * neighbouring string ringing in sympathy simply takes the reading
     * over, since it is often the louder one. The lock cannot go stale,
     * because every pluck clears it and re-opens the full range. */
    best = -1;
    if (lo > 0.0f && hi > 0.0f) {
        lo_i = (int)lo;
        hi_i = (int)(hi + 1.0f);
        if (lo_i < t->tau_min) lo_i = t->tau_min;
        if (hi_i > tmax)       hi_i = tmax;
        if (lo_i < hi_i) best = yin_search(cmnd, lo_i, hi_i, tmax);
    }
    if (best < 0) best = yin_search(cmnd, t->tau_min, tmax, tmax);
    if (best > t->tau_min) best = prefer_shorter(cmnd, best, t->tau_min);

    if (best <= t->tau_min || best >= tmax) return 0.0f;
    if (clarity) *clarity = cmnd[best];

    a = cmnd[best - 1];
    b = cmnd[best];
    c = cmnd[best + 1];
    denom = a - 2.0f * b + c;
    shift = (fabsf(denom) > 1e-20f) ? (0.5f * (a - c) / denom) : 0.0f;
    if (shift > 1.0f)  shift = 1.0f;
    if (shift < -1.0f) shift = -1.0f;

    period = (float)best + shift;
    if (period < 1.0f) return 0.0f;
    return (float)(t->dec_rate / period);
}

/* Refine the period over a lag spanning several periods: the residual
 * interpolation error is divided by the number of periods spanned, which
 * is where most of the remaining jitter came from. */
static float refine_period(const TunerCore* t, float p0)
{
    const float* x = t->scratch + (YIN_SCRATCH - REFINE_NEED);
    int   K, lag0, l, j, best_l;
    float best_v = 0.0f, dm1, d0, dp1, denom, shift, lag, refined;
    float v[7];

    if (p0 < 4.0f) return p0;
    K = (int)((float)REFINE_SPAN / p0);
    if (K < 2) return p0;                 /* nothing to gain */
    lag0 = (int)(p0 * (float)K + 0.5f);
    if (lag0 < 4 || lag0 + 3 + REFINE_W > REFINE_NEED) return p0;

    best_l = -1;
    for (l = -3; l <= 3; ++l) {
        const float* q = x + lag0 + l;
        float sum = 0.0f;
        for (j = 0; j < REFINE_W; ++j) {
            const float dd = x[j] - q[j];
            sum += dd * dd;
        }
        v[l + 3] = sum;
        if (best_l < 0 || sum < best_v) { best_v = sum; best_l = l; }
    }
    if (best_l <= -3 || best_l >= 3) return p0;   /* minimum not bracketed */

    dm1 = v[best_l + 2];
    d0  = v[best_l + 3];
    dp1 = v[best_l + 4];
    denom = dm1 - 2.0f * d0 + dp1;
    shift = (fabsf(denom) > 1e-20f) ? (0.5f * (dm1 - dp1) / denom) : 0.0f;
    if (shift > 1.0f)  shift = 1.0f;
    if (shift < -1.0f) shift = -1.0f;

    lag = (float)(lag0 + best_l) + shift;
    refined = lag / (float)K;
    /* a refined value far from the coarse one means we locked onto the
     * wrong multiple: keep the coarse one */
    if (refined < p0 * 0.99f || refined > p0 * 1.01f) return p0;
    return refined;
}

static float median_push(TunerCore* t, float v)
{
    float tmp[MEDIAN_N];
    int   i, j;

    t->med_buf[t->med_w] = v;
    t->med_w = (t->med_w + 1) % MEDIAN_N;
    if (t->med_n < MEDIAN_N) ++t->med_n;

    for (i = 0; i < t->med_n; ++i) tmp[i] = t->med_buf[i];
    for (i = 1; i < t->med_n; ++i) {          /* insertion sort, n <= 5 */
        const float k = tmp[i];
        for (j = i - 1; j >= 0 && tmp[j] > k; --j) tmp[j + 1] = tmp[j];
        tmp[j + 1] = k;
    }
    return tmp[t->med_n / 2];
}

static int level_from_cents(float c, int cur)
{
    static const float up[3]   = { IN_TUNE_CENTS, LEVEL2_CENTS, LEVEL3_CENTS };
    static const float dn[3]   = { IN_TUNE_CENTS - HYST_1,
                                   LEVEL2_CENTS - HYST_2,
                                   LEVEL3_CENTS - HYST_3 };
    const float a      = fabsf(c);
    const int   curmag = (cur < 0) ? -cur : cur;
    int lvl = 0, i;

    for (i = 0; i < 3; ++i) {
        const float th = (curmag > i) ? dn[i] : up[i];
        if (a > th) lvl = i + 1;
    }
    if (lvl == 0) return 0;
    return (c > 0.0f) ? lvl : -lvl;
}

/* ------------------------------------------------------------------ */
/* Label building                                                      */
/* ------------------------------------------------------------------ */

/* field of 7: '-' fill, note centred, growing arrows on the sharp/flat side */
static void build_tuner_label(TunerCore* t, char* out)
{
    char        buf[TUNER_LABEL_LEN + 1];
    const char* name;
    int         len, off, i, level, slots;

    for (i = 0; i < TUNER_LABEL_LEN; ++i) buf[i] = '-';
    buf[TUNER_LABEL_LEN] = '\0';

    if (!t->have_pitch) {
        if (t->mode_auto) {
            memcpy(buf, "--   --", TUNER_LABEL_LEN);
        } else {
            name = kNoteName[kTargetMidi[t->target] % 12];
            len  = (int)strlen(name);
            off  = (TUNER_LABEL_LEN - len) / 2;
            memcpy(buf + off, name, (size_t)len);
        }
        strcpy(out, buf);
        return;
    }

    name = kNoteName[t->note_index];
    len  = (int)strlen(name);
    off  = (TUNER_LABEL_LEN - len) / 2;
    memcpy(buf + off, name, (size_t)len);

    if (t->disp_level == 0) {
        /* in tune: fill the field, arrows converging on the note */
        for (i = 0; i < off; ++i)                    buf[i] = '>';
        for (i = off + len; i < TUNER_LABEL_LEN; ++i) buf[i] = '<';
        strcpy(out, buf);
        return;
    }

    level = (t->disp_level < 0) ? -t->disp_level : t->disp_level;

    if (t->disp_level > 0) {           /* sharp: markers to the right */
        slots = TUNER_LABEL_LEN - (off + len);
        if (level > slots) level = slots;
        for (i = 0; i < level; ++i) buf[off + len + i] = '>';
    } else {                           /* flat: markers to the left */
        slots = off;
        if (level > slots) level = slots;
        for (i = 0; i < level; ++i) buf[off - 1 - i] = '<';
    }
    strcpy(out, buf);
}

static void build_needle_label(TunerCore* t, char* out);
static const char* cents_text(float c);
static void flash(TunerCore* t, const char* text);

/* Strobe look: a pattern that scrolls, fast when you are far, slowing as
 * you approach, and standing still when you are right. It is the closest
 * thing to a real strobe disc that seven characters allow, and it is what
 * the engine now measures anyway. */
static void build_strobe_label(TunerCore* t, char* out)
{
    char buf[TUNER_LABEL_LEN + 1];
    int  i, p;

    if (!t->have_pitch) { strcpy(out, "- - - -"); return; }
    if (t->disp_level == 0) { build_needle_label(t, out); return; }

    p = ((t->strobe_pos % 3) + 3) % 3;
    for (i = 0; i < TUNER_LABEL_LEN; ++i)
        buf[i] = (((i + p) % 3) == 0) ? '=' : '-';
    buf[TUNER_LABEL_LEN] = '\0';
    strcpy(out, buf);
}

/* Numbers, for whoever would rather read than interpret. */
static void build_number_label(TunerCore* t, char* out)
{
    const char* name;
    if (!t->have_pitch) { strcpy(out, "--   --"); return; }
    name = t->mode_auto ? kNoteName[t->note_index]
                        : kNoteName[kTargetMidi[t->target] % 12];
    {
        char c[5];
        strncpy(c, cents_text(t->cents), 4);
        c[4] = '\0';
        snprintf(out, TUNER_LABEL_LEN + 1, "%-2s %4s", name, c);
    }
}

/* Just the note, as large and as calm as seven characters get: for when
 * the question is which note this is, not how far off. */
static void build_note_label(TunerCore* t, char* out)
{
    const char* name;
    int len;
    if (!t->have_pitch) { strcpy(out, "   -   "); return; }
    name = t->mode_auto ? kNoteName[t->note_index]
                        : kNoteName[kTargetMidi[t->target] % 12];
    len = (int)strlen(name);
    memset(out, ' ', TUNER_LABEL_LEN);
    out[TUNER_LABEL_LEN] = '\0';
    memcpy(out + (TUNER_LABEL_LEN - len) / 2, name, (size_t)len);
}

/* Needle layout.
 *
 * The note letter is the needle and a fixed tick marks the target, so the
 * eye gets both readings at once: where you are, and where you must land.
 * Without the tick the letter slid across an empty field with nothing to
 * measure it against.
 *
 *     E--|---   very flat        ---|E--   slightly sharp
 *     -E-|---                    ---|-E-
 *     --E|---   slightly flat    ---|--E   very sharp
 *     >>[E]<<   in tune: brackets close on the note
 *     ---|---   listening, nothing heard yet
 */
#define NEEDLE_TICK 3

static void build_needle_label(TunerCore* t, char* out)
{
    char        buf[TUNER_LABEL_LEN + 1];
    const char* name;
    int         len, i, start, p, inner, left;

    for (i = 0; i < TUNER_LABEL_LEN; ++i) buf[i] = '-';
    buf[TUNER_LABEL_LEN] = '\0';

    if (!t->have_pitch) {
        if (t->mode_auto) {
            buf[NEEDLE_TICK] = '|';        /* the target, still waiting */
        } else {
            name = kNoteName[kTargetMidi[t->target] % 12];
            len  = (int)strlen(name);
            memcpy(buf + (TUNER_LABEL_LEN - len) / 2, name, (size_t)len);
        }
        strcpy(out, buf);
        return;
    }

    name = kNoteName[t->note_index];
    len  = (int)strlen(name);
    p    = t->disp_level;

    if (p == 0) {                          /* in tune */
        inner = len + 2;                   /* brackets included */
        left  = (TUNER_LABEL_LEN - inner) / 2;
        for (i = 0; i < left; ++i)                       buf[i] = '>';
        for (i = left + inner; i < TUNER_LABEL_LEN; ++i) buf[i] = '<';
        buf[left] = '[';
        memcpy(buf + left + 1, name, (size_t)len);
        buf[left + 1 + len] = ']';
        strcpy(out, buf);
        return;
    }

    buf[NEEDLE_TICK] = '|';
    /* a two character name grows away from the tick, never over it */
    start = (p > 0) ? (NEEDLE_TICK + p) : (NEEDLE_TICK + p - (len - 1));
    if (start < 0)                     start = 0;
    if (start + len > TUNER_LABEL_LEN) start = TUNER_LABEL_LEN - len;
    memcpy(buf + start, name, (size_t)len);
    strcpy(out, buf);
}

/* "OK", "+12", "-7": short enough for the value line of a footswitch. */
static const char* cents_text(float c)
{
    static char buf[ENC_LABEL_LEN + 1];
    int v = (int)(c + (c >= 0.0f ? 0.5f : -0.5f));
    if (v > 99)  v = 99;
    if (v < -99) v = -99;
    if (v == 0) return "OK";
    snprintf(buf, sizeof(buf), "%+d", v);
    return buf;
}

/* The encoder has room the footswitch has not: a title of 8, a value of
 * 8, a unit of 7, and a bar. So it gets the whole reading at once —
 * which note, how far off as a needle, how far off as a number, and the
 * same error again as a bar whose middle means in tune. */
static void build_encoder_view(TunerCore* t)
{
    char  buf[ENC_LABEL_LEN + 1];
    char  needle[TUNER_LABEL_LEN + 1];
    int   octave;
    float pos;

    /* a change being named takes the readout too (BUILD9): the encoders are where it was made */
    if (t->now_ms < t->flash_until_ms) {
        ui_label(t, TUNER_SURF_SEL, t->flash);   ui_value(t, TUNER_SURF_SEL, "");   ui_unit(t, TUNER_SURF_SEL, "");
        ui_label(t, TUNER_SURF_WHEEL, t->flash); ui_value(t, TUNER_SURF_WHEEL, ""); ui_unit(t, TUNER_SURF_WHEEL, "");
        return;
    }
    if (t->mode_auto && !t->have_pitch) {
        ui_label(t, TUNER_SURF_SEL, "CHROM");
    } else if (t->mode_auto) {
        octave = (int)(t->prev_ref_midi + 0.5f) / 12 - 1;
        if (octave < 0) octave = 0;
        if (octave > 9) octave = 9;
        snprintf(buf, sizeof(buf), "%s%d", kNoteName[t->note_index], octave);
        ui_label(t, TUNER_SURF_SEL, buf);
    } else {
        octave = kTargetMidi[t->target] / 12 - 1;
        if (octave < 0) octave = 0;
        if (octave > 9) octave = 9;
        snprintf(buf, sizeof(buf), "%s%d", kNoteName[kTargetMidi[t->target] % 12],
                 octave);
        ui_label(t, TUNER_SURF_SEL, buf);
    }

    if (t->style) build_needle_label(t, needle);
    else          build_tuner_label(t, needle);
    ui_value(t, TUNER_SURF_SEL, needle);
    ui_label(t, TUNER_SURF_WHEEL, t->label[TUNER_SURF_SEL]);
    ui_value(t, TUNER_SURF_WHEEL, needle);

    if (!t->have_pitch) {
        ui_unit(t, TUNER_SURF_SEL, "");
        ui_unit(t, TUNER_SURF_WHEEL, "");
        t->ind_q = 25;                       /* bar at rest in the middle */
        return;
    }
    {
        char cbuf[ENC_UNIT_LEN + 1];
        const char* ct = cents_text(t->cents);
        if (strcmp(ct, "OK") == 0) ct = "0";      /* never "OK C" */
        strncpy(cbuf, ct, ENC_UNIT_LEN - 2);
        cbuf[ENC_UNIT_LEN - 2] = '\0';
        strcat(cbuf, " C");
        ui_unit(t, TUNER_SURF_SEL, cbuf);
        ui_unit(t, TUNER_SURF_WHEEL, cbuf);
    }

    /* the bar cannot be centred by the firmware, so we centre it
     * ourselves: half full IS in tune, and the reading is +/- 50 cents */
    pos = (t->cents + 50.0f) / 100.0f;
    if (pos < 0.0f) pos = 0.0f;
    if (pos > 1.0f) pos = 1.0f;
    t->ind_q = (int)(pos * 50.0f + 0.5f);
}

/* ------------------------------------------------------------------ */
/* Gestures                                                            */
/* ------------------------------------------------------------------ */

static void set_mute(TunerCore* t, int on)
{
    t->muted = on;
    /* When the mute is switched off the state still exists — it is what
     * lights the LED and says you are tuning — but the sound goes on.
     * Tuning quietly while the last chord rings is a real thing to do. */
    t->gain_target = (on && t->mute_on) ? 0.0f : 1.0f;
    led_changed(t);
}

/* AUTO -> E -> A -> D -> G -> B -> E -> AUTO. One list, reachable from the
 * foot alone; the encoder is only a faster way into the same list.
 * No popup here: walking is silent, and a single message announces the
 * landing once the foot stops. Otherwise five steps would freeze the
 * screen five times in a row, exactly when the player wants to see it. */
/* String by string selection has been dropped: the tuner is chromatic and
 * nothing else, so there is nothing to walk and nothing to announce. The
 * two selection ports survive as DISPLAY surfaces only — removing them
 * would break any pedalboard that already refers to them. */

static void gesture_short(TunerCore* t)
{
    switch (t->probe) {
    case 1: t->pc_index = (t->pc_index + 1) % NPROBE_CHARS; break;
    case 2: t->pr_index = (t->pr_index + 1) % NPROBE_RATES; break;
    case 3: break;   /* every press is a measurement: never lose one */
    default:
        /* Mute is the shortest gesture and works in BOTH modes, so the
         * sound always comes back the same way. Losing that is what
         * trapped the first person who tried this plugin. */
        set_mute(t, !t->muted);
        flash(t, t->muted ? "MUTE" : "SOUND");
        break;
    }
}

static void advance_source(TunerCore* t)
{
    t->source = (t->source + 1) % 3;
}

/* Only ONE threshold to aim for now: under it the press walks, over it it
 * mutes. There is no window to land inside any more. */
static void flash(TunerCore* t, const char* text)
{
    strncpy(t->flash, text, ENC_LABEL_LEN);
    t->flash[ENC_LABEL_LEN] = '\0';
    t->flash_until_ms = t->now_ms + (uint64_t)FLASH_MS;
}

/* Walking the strings: only in string by string, and only from the
 * middle press, so the short one stays free for the mute. */
static void gesture_medium(TunerCore* t)
{
    char buf[ENC_LABEL_LEN + 1];
    if (t->probe != 0 || t->mode_auto) return;
    t->target = (t->target + 1) % 6;
    t->lock_tau = 0.0f;
    snprintf(buf, sizeof(buf), "STR %s", kNoteName[kTargetMidi[t->target] % 12]);
    flash(t, buf);
}

/* ---- six strings at once ---- */

static void poly_retune(TunerCore* t, float ref_a)
{
    int k, j;
    t->poly_ref = ref_a;
    for (k = 0; k < 8; ++k) {
        PolyCh* c = &t->poly[k];
        double sn, cs, fc;
        memset(c, 0, sizeof(*c));
        /* 6 and 7 listen one octave above the B and the high E: up there
         * only the 6th and 8th harmonics of the low strings can interfere,
         * and they are far weaker than the 3rd and 4th */
        c->f0 = (k < 6) ? note_frequency(ref_a, kTargetMidi[k])
                        : 2.0f * note_frequency(ref_a, kTargetMidi[k - 2]);
        t_sincos(2.0 * M_PI * (double)c->f0 / t->dec_rate, &sn, &cs);
        c->cs = (float)cs; c->sn = (float)sn;
        c->re = 1.0f; c->im = 0.0f; c->norm = 1024;
        fc = 0.04 * (double)c->f0;             /* ~ +/-60 cents */
        if (fc < 5.0) fc = 5.0;
        c->a = (float)(2.0 * M_PI * fc / t->dec_rate);
        if (c->a > 0.5f) c->a = 0.5f;
        for (j = 0; j < POLY_POLES; ++j) { c->i[j] = 0.0f; c->q[j] = 0.0f; }
    }
    t->poly_count = 0;
    t->poly_settle = 3;
    t->poly_any = 0; t->poly_all_ok = 0; t->poly_worst = 0.0f;
    t->poly_show = 0; t->poly_many = 0; t->poly_few = 0;
}

static void poly_feed(TunerCore* t, float x)
{
    int k, j;
    for (k = 0; k < 8; ++k) {
        PolyCh* c = &t->poly[k];
        float re = c->re * c->cs - c->im * c->sn;
        float im = c->re * c->sn + c->im * c->cs;
        float i0, q0, cross, dot;
        if (--c->norm <= 0) {
            const float n = 1.5f - 0.5f * (re * re + im * im);
            re *= n; im *= n; c->norm = 1024;
        }
        c->re = re; c->im = im;
        i0 = x * re; q0 = -x * im;
        for (j = 0; j < POLY_POLES; ++j) {
            c->i[j] += c->a * (i0 - c->i[j]);
            c->q[j] += c->a * (q0 - c->q[j]);
            if (fabsf(c->i[j]) < 1e-20f) c->i[j] = 0.0f;
            if (fabsf(c->q[j]) < 1e-20f) c->q[j] = 0.0f;
            i0 = c->i[j]; q0 = c->q[j];
        }
        cross = c->pi * q0 - c->pq * i0;
        dot   = c->pi * i0 + c->pq * q0;
        if (dot > 1e-24f) { c->ph += cross / dot; c->mag += dot; ++c->cnt; }
        c->pi = i0; c->pq = q0;
    }
}

static void poly_read(TunerCore* t)
{
    float m[8], raw[8], top = 0.0f, worst = 0.0f;
    int   valid[8], k, any = 0, all_ok = 1, clean = 0;

    for (k = 0; k < 8; ++k) {
        PolyCh* c = &t->poly[k];
        valid[k] = 0; m[k] = 0.0f; raw[k] = 0.0f;
        if (c->cnt >= 32) {
            const float mean = c->ph / (float)c->cnt;
            const float df   = (float)(mean * t->dec_rate / (2.0 * M_PI));
            const float ratio = (c->f0 + df) / c->f0;
            m[k] = c->mag / (float)c->cnt;
            if (ratio > 0.9f && ratio < 1.1f) {
                raw[k] = 1200.0f * t_log2f(ratio);
                valid[k] = raw[k] > -70.0f && raw[k] < 70.0f;
            }
        }
        c->ph = 0.0f; c->mag = 0.0f; c->cnt = 0;
        if (k < 6 && m[k] > top) top = m[k];
    }
    if (t->poly_settle > 0) { --t->poly_settle; return; }

    for (k = 0; k < 6; ++k) {
        PolyCh* c = &t->poly[k];
        float floor_m = POLY_REL_MAG * top, value = raw[k];
        int heard;
        if (k < 4) {
            heard = valid[k] && m[k] > STROBE_MIN_MAG && m[k] > floor_m;
        } else {
            /* B and high E share their pitch with harmonics of the low
             * strings: 3 x low E is the B, 4 x low E and 3 x A are the high
             * E. Loudness alone cannot tell them apart (too strict and the
             * real string is refused, too loose and a lone low E shows a
             * ghost B). So: listen on the pitch AND one octave up, keep the
             * clearer of the two, and accept it when it is loud, OR when it
             * sits where no low string's harmonic would be, OR when the four
             * clean strings say this is a full strum. */
            const float lo = (k == 4) ? m[0] : (m[0] > m[1] ? m[0] : m[1]);
            const int   h  = k + 2;
            const int own_ok = valid[k] && m[k] > STROBE_MIN_MAG && m[k] > floor_m;
            const int oct_ok = valid[h] && m[h] > STROBE_MIN_MAG * 0.25f && m[h] > 0.25f * floor_m;
            const float ro = own_ok ? m[k] / (POLY_HARM  * lo + 1e-20f) : 0.0f;
            const float rh = oct_ok ? m[h] / (POLY_HARM2 * lo + 1e-20f) : 0.0f;
            heard = 0;
            if (own_ok || oct_ok) {
                const int   pick = (rh >= ro) ? h : k;
                const float best = (rh >= ro) ? rh : ro;
                int far = 1;
                value = raw[pick];
                if (t->poly[0].have && fabsf(value - (t->poly[0].cents + (k == 4 ? 2.0f : 0.0f))) < 6.0f) far = 0;
                if (k == 5 && t->poly[1].have && fabsf(value - (t->poly[1].cents + 2.0f)) < 6.0f) far = 0;
                heard = best > 1.0f || far || clean >= 3;
            }
        }
        if (heard) {
            if (k < 4) ++clean;       /* heard NOW: a string merely held over does not vote */
            if (!c->have) { c->cents = value; c->have = 1; }
            else c->cents += (k >= 4 ? 0.20f : 0.35f) * (value - c->cents);
            c->miss = 0;
        } else if (c->have && ++c->miss > POLY_MISS) {
            c->have = 0; c->ok = 0;
        }
        if (c->have) {
            const float ac = fabsf(c->cents);
            if (ac <= POLY_ENTER) c->ok = 1;
            else if (ac > POLY_LEAVE) c->ok = 0;
            any = 1;
            if (!c->ok) all_ok = 0;
            if (ac > fabsf(worst)) worst = c->cents;
        }
    }
    t->poly_any = any;
    t->poly_all_ok = any && all_ok;
    t->poly_worst = worst;

    /* AUTO spots a strum by itself. Only E A D G vote: nothing a single
     * note does can light three of them, while a lone low E does wake the
     * B and high E channels. The bars stay until all but one have died. */
    if (clean >= 3) { t->poly_few = 0; if (++t->poly_many >= 7) t->poly_show = 1;   /* 300 ms: a pluck's click rings every channel for a while */ }
    else {
        t->poly_many = 0;
        if (clean <= 1) { if (++t->poly_few >= 10) t->poly_show = 0; }
        else t->poly_few = 0;
    }
}

/* the text screen, when nothing is drawn: one sign per string */
static void build_poly_label(TunerCore* t, char* out)
{
    int k;
    for (k = 0; k < 6; ++k) {
        const PolyCh* c = &t->poly[k];
        out[k] = !c->have ? '.' : c->ok ? '=' : (c->cents < 0.0f ? '-' : '+');
    }
    out[6] = 0;
}

static void gesture_mode(TunerCore* t)
{
    char buf[ENC_LABEL_LEN + 1];
    if (t->probe == 3) {
        /* the clear waits for the release, so this press is still timed */
        t->pt_reset_pending = 1;
        return;
    }
    if (t->probe != 0) return;
    /* AUTO -> string by string -> six strings -> AUTO */
    t->lock_tau = 0.0f;
    if (t->mode_poly) {
        t->mode_poly = 0;
        flash(t, "AUTO");
    } else if (!t->mode_auto) {
        t->mode_auto = 1;
        t->mode_poly = 1;
        t->poly_ref = 0.0f;       /* retuned on the next block */
        flash(t, "POLY");
    } else {
        t->mode_auto = 0;
        t->poly_show = 0;
        snprintf(buf, sizeof(buf), "STR %s",
                 kNoteName[kTargetMidi[t->target] % 12]);
        flash(t, buf);
    }
}

/* ------------------------------------------------------------------ */
/* Life cycle                                                          */
/* ------------------------------------------------------------------ */

TunerCore* tuner_new(double sample_rate)
{
    TunerCore* t;
    int decim;

    if (!(sample_rate > 1000.0)) return NULL;
    t = (TunerCore*)calloc(1, sizeof(TunerCore));
    if (!t) return NULL;

    decim = (int)floor(sample_rate / DEC_RATE_TARGET + 0.5);
    if (decim < 1)  decim = 1;
    if (decim > 16) decim = 16;

    t->sample_rate = sample_rate;
    t->decim       = decim;
    t->dec_rate    = sample_rate / (double)decim;

    /* 4th order Butterworth, well below the decimated Nyquist */
    /* 4th order: an acoustic body resonance sits only half an octave
     * below the low E, a gentle slope does not remove enough of it */
    biquad_highpass(&t->hp1, HP_HZ, sample_rate, 0.54120f);
    biquad_highpass(&t->hp2, HP_HZ, sample_rate, 1.30656f);
    biquad_lowpass(&t->lp1, 1100.0, sample_rate, 0.54120f);
    biquad_lowpass(&t->lp2, 1100.0, sample_rate, 1.30656f);

    t->st_lp_a = (float)(2.0 * M_PI * STROBE_LP_HZ / t->dec_rate);
    if (t->st_lp_a > 0.5f) t->st_lp_a = 0.5f;

    t->tau_min = (int)(t->dec_rate / 1050.0);
    if (t->tau_min < 3) t->tau_min = 3;

    t->mode_auto   = 1;    /* chromatic, always */
    t->target      = 0;
    t->style       = 1;
    t->gain        = 1.0f;
    t->gain_target = 1.0f;
    t->fade_step   = (float)(1000.0 / (FADE_MS * sample_rate));

    t->led = TUNER_LED_OFF;
    t->led_valid = 0;
    t->led_force = 1;
    t->source = 0;                 /* input 1, as before */
    t->mute_on = 1;
    forget_screen(t);

    tuner_activate(t);
    return t;
}

void tuner_free(TunerCore* t) { free(t); }

void tuner_set_ui(TunerCore* t, const TunerUI* ui)
{
    if (!t) return;
    if (ui) t->ui = *ui;
    else    memset(&t->ui, 0, sizeof(t->ui));
    forget_screen(t);      /* a new sink knows nothing: resend everything */
    t->led_valid = 0;
    t->led_force = 1;
}

void tuner_activate(TunerCore* t)
{
    if (!t) return;
    memset(t->ring, 0, sizeof(t->ring));
    t->ring_w = 0;
    t->hop_count = 0;
    t->filled = 0;
    t->analysis_due = 0;
    t->job = 0;
    t->decim_count = 0;
    t->hp1.z1 = t->hp1.z2 = t->hp2.z1 = t->hp2.z2 = 0.0f;
    t->hop_acc = 0.0f;
    t->hop_prev = 0.0f;
    t->full_until_ms = 0;
    t->quiet_until_ms = 0;
    t->lock_miss = 0;
    t->lp1.z1 = t->lp1.z2 = t->lp2.z1 = t->lp2.z2 = 0.0f;
    t->lock_tau = 0.0f;
    t->have_pitch = 0;
    t->freq = 0.0f;
    t->cents = 0.0f;
    t->med_n = 0;
    t->med_w = 0;
    t->have_smooth = 0;
    t->have_ref = 0;
    t->disp_level = 0;
    t->pressed = 0;
    t->gesture_consumed = 0;
    t->hint_level = 0;
    t->frames = 0;
    t->now_ms = 0;
    t->last_push_ms = 0;
    t->last_flush_ms = 0;
    forget_screen(t);
    t->led_valid = 0;
    t->led_force = 1;
    t->probe_prev = -1;
    t->have_prev_ctl = 0;
    t->popup_until_ms = 0;
    t->flash_until_ms = 0;
}

/* ------------------------------------------------------------------ */
/* Probe labels                                                        */
/* ------------------------------------------------------------------ */

static void probe_charset(TunerCore* t, char* out)
{
    unsigned char c = kProbeChars[t->pc_index];
    /* 'o' delimiters: letters are certainly in the font, the char is not */
    int idx = (t->pc_index + 1) % 100;
    snprintf(out, TUNER_LABEL_LEN + 1, "%02d O%cO", idx, (char)c);
}

static void probe_rate(TunerCore* t, char* out)
{
    int   rate = kProbeRates[t->pr_index];
    int   i;
    char  sweep[5];
    uint64_t period = (uint64_t)(1000 / (rate > 0 ? rate : 1));
    if (period < 1) period = 1;

    if (t->now_ms - t->pr_last_ms >= period) {
        t->pr_last_ms = t->now_ms;
        t->pr_pos = (t->pr_pos + 1) & 3;
    }
    for (i = 0; i < 4; ++i) sweep[i] = '.';
    sweep[t->pr_pos] = '*';
    sweep[4] = '\0';
    snprintf(out, TUNER_LABEL_LEN + 1, "%3d%s", rate, sweep);
}

static void probe_press(TunerCore* t, char* out)
{
    uint32_t v;
    char     tag;

    if (t->pressed) {
        v = (uint32_t)(t->now_ms - t->press_start_ms);
        if (v > 99999u) v = 99999u;
        snprintf(out, TUNER_LABEL_LEN + 1, "P%5u", v);
        return;
    }
    if (!t->pt_have) { strcpy(out, "P    -"); return; }

    if (t->now_ms - t->pt_cycle_ms >= 1500) {
        t->pt_cycle_ms = t->now_ms;
        t->pt_cycle = (t->pt_cycle + 1) % 3;
    }
    switch (t->pt_cycle) {
    case 1:  tag = 'm'; v = t->pt_min; break;
    case 2:  tag = 'M'; v = t->pt_max; break;
    default: tag = 'L'; v = t->pt_last; break;
    }
    if (v > 99999u) v = 99999u;
    snprintf(out, TUNER_LABEL_LEN + 1, "%c%5u", tag, v);
}

/* ------------------------------------------------------------------ */
/* run                                                                 */
/* ------------------------------------------------------------------ */

void tuner_run(TunerCore* t, const float* in1, const float* in2, float* out, float* out2,
               uint32_t nframes, const TunerCtl* ctl,
               float* cents_out, float* freq_out)
{
    uint32_t n;
    int      probe, pressed;
    float    ref_a, long_ms;
    char     lab[ENC_LABEL_LEN + 1];
    int      display_due;

    if (!t || !ctl) return;

    probe = (int)(ctl->probe + 0.5f);
    if (probe < 0) probe = 0;
    if (probe > 3) probe = 3;

    ref_a = ctl->ref_a;
    if (!(ref_a > 380.0f && ref_a < 500.0f)) ref_a = 440.0f;
    if (t->mode_auto && t->poly_ref != ref_a) poly_retune(t, ref_a);

    long_ms = ctl->long_ms;
    if (!(long_ms >= 120.0f && long_ms <= 1200.0f)) long_ms = 400.0f;


    {
        const int me = (ctl->mute_on > 0.5f) ? 1 : 0;
        if (me != t->mute_on) {
            t->mute_on = me;
            t->gain_target = (t->muted && me) ? 0.0f : 1.0f;
        }
    }
    {
        int lk = (int)(ctl->look + 0.5f);
        if (lk < 0) lk = 0;
        if (lk > 4) lk = 4;
        if (lk != t->look) {
            static const char* const kLookFlash[5] = { "L ARROWS", "L NEEDLE", "L STROBE", "L NUMBER", "L NOTE" };
            t->look = lk; forget_screen(t);
            if (t->have_prev_ctl) flash(t, kLookFlash[lk]);   /* not the look the pedalboard starts with */
        }
    }

    if (!t->have_prev_ctl) {
        t->prev_source_ctl = ctl->source;
        t->prev_sel_ctl    = ctl->sel;
        t->prev_wheel_ctl  = ctl->wheel;
        /* A pedalboard saved with Mode on "6 strings" or Cut on must come
         * back that way: start from the defaults so the first block sees
         * the saved values as a change and applies them. */
        t->prev_mode_ctl   = 0.0f;
        t->prev_cut_ctl    = 0.0f;
        t->have_prev_ctl   = 1;
    }
    /* An encoder click yields ONE value change and no release, so these
     * contacts must act on the change itself, never on a press pattern. */
    if (ctl->source != t->prev_source_ctl) {
        t->prev_source_ctl = ctl->source;
        advance_source(t);
    }
    /* The two knobs of BUILD6. Only their CHANGES are read: the foot can
     * still move the mode and the mute on its own, and a knob left where
     * it was must not pull them back. */
    if (ctl->mode_sel != t->prev_mode_ctl) {
        int m = (int)(ctl->mode_sel + 0.5f);
        t->prev_mode_ctl = ctl->mode_sel;
        if (m < 0) m = 0;
        if (m > 7) m = 7;
        if (t->probe == 0) {
            char buf[ENC_LABEL_LEN + 1];
            t->lock_tau = 0.0f;
            if (m == 0) {
                t->mode_auto = 1; t->mode_poly = 0;
                flash(t, "AUTO");
            } else if (m == 1) {
                if (!t->mode_poly) t->poly_ref = 0.0f;
                t->mode_auto = 1; t->mode_poly = 1;
                flash(t, "POLY");
            } else {
                t->mode_auto = 0; t->mode_poly = 0; t->poly_show = 0;
                t->target = m - 2;
                snprintf(buf, sizeof(buf), "STR %s", kNoteName[kTargetMidi[t->target] % 12]);
                flash(t, buf);
            }
        }
    }
    if (ctl->cut != t->prev_cut_ctl) {
        const int on = ctl->cut > 0.5f;
        t->prev_cut_ctl = ctl->cut;
        if (t->probe == 0 && on != t->muted) {
            set_mute(t, on);
            flash(t, on ? "MUTE" : "SOUND");
        }
    }
    t->prev_sel_ctl   = ctl->sel;      /* display surfaces, nothing to do */
    t->prev_wheel_ctl = ctl->wheel;

    if (probe != t->probe_prev) {
        t->probe = probe;
        t->probe_prev = probe;
        forget_screen(t);
        led_changed(t);
    }

    /* ---- audio path + analysis ---- */
    for (n = 0; n < nframes; ++n) {
        const float a = in1 ? in1[n] : 0.0f;
        const float b = in2 ? in2[n] : 0.0f;
        const float x = (t->source == 0) ? a : ((t->source == 1) ? b : (a + b));
        float       y;

        /* mute fade */
        if (t->gain < t->gain_target) {
            t->gain += t->fade_step;
            if (t->gain > t->gain_target) t->gain = t->gain_target;
        } else if (t->gain > t->gain_target) {
            t->gain -= t->fade_step;
            if (t->gain < t->gain_target) t->gain = t->gain_target;
        }
        if (out) out[n] = a * t->gain;
        if (out2) out2[n] = b * t->gain;

        /* analysis chain works on the input, muted or not */
        y = biquad_tick(&t->hp2, biquad_tick(&t->hp1, x));
        y = biquad_tick(&t->lp2, biquad_tick(&t->lp1, y));

        if (++t->decim_count >= t->decim) {
            t->decim_count = 0;
            t->ring[t->ring_w] = y;
            t->ring_w = (t->ring_w + 1) & (RING_LEN - 1);
            if (t->filled < YIN_SCRATCH) ++t->filled;
            strobe_feed(t, y);
            if (t->mode_auto) {      /* chromatic too: it watches for a strum */
                poly_feed(t, y);
                if (++t->poly_count >= HOP) { t->poly_count = 0; poly_read(t); }
            }
            t->hop_acc += y * y;
            if (++t->hop_count >= HOP) {
                /* A pluck is a sharp rise in energy. Sympathetic ringing
                 * is not: it builds gently. This is the only thing that
                 * tells the played string from its neighbours, because
                 * the neighbours are often the louder ones by the time
                 * the thin string has decayed. */
                const float e = t->hop_acc / (float)HOP;
                if (e > t->hop_prev * ONSET_RISE
                    && e > GATE_RMS * GATE_RMS * 4.0f) {
                    /* Hold off until the analysis window holds nothing but
                     * the new note: that is the one moment the plucked
                     * string is louder than everything ringing around it. */
                    /* Wait only long enough for a SHORT window to hold
                     * nothing but the new note: a rough answer in fifty
                     * milliseconds beats a perfect one in a hundred and
                     * ten, and the window grows once the note is known. */
                    t->quiet_until_ms = t->now_ms + (uint64_t)
                        (1000.0 * (YIN_WFIRST + YIN_TAUMAX) / t->dec_rate);
                    t->full_until_ms = t->quiet_until_ms + (uint64_t)ONSET_OPEN_MS;
                    t->lock_tau = 0.0f;
                    t->lock_miss = 0;
                    t->med_n = 0;
                    t->med_w = 0;
                    t->have_smooth = 0;
                    t->have_ref = 0;
                }
                t->hop_prev = e;
                t->hop_acc = 0.0f;
                t->hop_count = 0;
                t->analysis_due = 1;
            }
        }
    }

    t->frames += nframes;
    t->now_ms = (uint64_t)((double)t->frames * 1000.0 / t->sample_rate);

    /* one analysis per pass at most, right after a hop boundary */
    if (t->analysis_due && t->now_ms < t->quiet_until_ms) t->analysis_due = 0;

    t->analysis_ran = 0;
    if (t->job == 2) {
        /* the difference function is complete: finish in a block of its own */
        float lo = t->job_lo, hi = t->job_hi, clarity = 1.0f, f;
        t->job = 0;
        t->analysis_ran = 1;
        f = yin_finish(t, lo, hi, &clarity);
        if (clarity > CLARITY_MAX) {
            f = 0.0f;                          /* unsure: keep the last */
            /* a lock that keeps failing is a wrong lock: let it go */
            if (lo > 0.0f && ++t->lock_miss >= LOCK_MISS_MAX) {
                t->lock_tau = 0.0f;
                t->lock_miss = 0;
            }
        } else {
            t->lock_miss = 0;
        }

        if (f > 40.0f && f < 1100.0f) {
            float period, fr, midi_raw, midi_med, ref_midi, diff, a;

            /* The Goertzel check costs sixteen passes over the window.
             * It only matters when the coarse stage proposes a note other
             * than the one the strobe is already locked on. */
            if (!(t->st_f0 > 1.0f && f > t->st_f0 * 0.966f && f < t->st_f0 * 1.035f))
                f = reject_phantom(t, f);
            period = (float)(t->dec_rate / f);
            period = refine_period(t, period);
            fr = (float)(t->dec_rate / period);
            t->lock_tau = period;

            midi_raw = 69.0f + 12.0f * t_log2f(fr / ref_a);

            /* a jump of more than a quartertone is a new note, not noise */
            if (t->have_smooth && fabsf(midi_raw - t->midi_smooth) > 0.5f) {
                t->med_n = 0;
                t->med_w = 0;
                t->have_smooth = 0;
                t->have_ref = 0;
            }
            midi_med = median_push(t, midi_raw);

            if (!t->have_smooth) {
                t->midi_smooth = midi_med;
                t->freq        = fr;
                t->have_smooth = 1;
            } else {
                /* the steadier the reading, the heavier the smoothing */
                diff = fabsf(midi_med - t->midi_smooth);
                a = 0.30f;
                if (diff < 0.02f)      a = 0.05f;   /* under 2 cents  */
                else if (diff < 0.08f) a = 0.12f;   /* under 8 cents  */
                t->midi_smooth += a * (midi_med - t->midi_smooth);
                t->freq        += a * (fr - t->freq);
            }

            if (t->mode_auto) {
                ref_midi = (float)(int)(t->midi_smooth + 0.5f);
                /* keep the letter unless we are clearly on another note */
                if (t->have_ref
                    && fabsf(t->midi_smooth - t->prev_ref_midi) < NOTE_HYST)
                    ref_midi = t->prev_ref_midi;
                t->prev_ref_midi = ref_midi;
                t->have_ref = 1;
            } else {
                ref_midi = (float)kTargetMidi[t->target];
            }

            t->note_index = ((int)ref_midi % 12 + 12) % 12;

            /* Point the strobe at the note the coarse stage named.
             * Only on a real change, or the phase history would be
             * thrown away at every analysis. */
            {
                const int mi = (int)(ref_midi + 0.5f);
                const float ft = note_frequency(ref_a, mi);
                if (t->st_f0 <= 0.0f
                    || ft < t->st_f0 * 0.999f || ft > t->st_f0 * 1.001f)
                    strobe_retune(t, ft, fr);
            }

            t->cents = (t->midi_smooth - ref_midi) * 100.0f;
            t->disp_level = level_from_cents(t->cents, t->disp_level);
            t->have_pitch = 1;
            t->pitch_seen_ms = t->now_ms;
        } else if (!(t->have_pitch
                   && t->now_ms - t->pitch_seen_ms < (uint64_t)PITCH_HOLD_MS)) {
            t->have_pitch = 0;
            t->freq = 0.0f;
            t->have_smooth = 0;
            t->have_ref = 0;
            t->med_n = 0;
            t->med_w = 0;
            t->lock_tau = 0.0f;
        }
    } else if (t->job == 0 && t->analysis_due && t->filled >= YIN_SCRATCH) {
        int   i, start;
        float sum = 0.0f, msq;
        t->analysis_due = 0;

        start = (t->ring_w - YIN_SCRATCH) & (RING_LEN - 1);
        for (i = 0; i < YIN_SCRATCH; ++i) {
            const float v = t->ring[(start + i) & (RING_LEN - 1)];
            t->scratch[i] = v;
            sum += v * v;
        }
        msq = sum / (float)YIN_SCRATCH;

        if (msq < GATE_RMS * GATE_RMS) {
            t->analysis_ran = 1;
            if (t->have_pitch
                && t->now_ms - t->pitch_seen_ms < (uint64_t)PITCH_HOLD_MS) {
                /* thin strings die fast: keep the last reading briefly */
            } else {
                t->have_pitch = 0;
                t->freq = 0.0f;
                t->have_smooth = 0;
                t->have_ref = 0;
                t->med_n = 0;
                t->med_w = 0;
                t->disp_level = 0;
                t->lock_tau = 0.0f;
            }
        } else {
            float lo = 0.0f, hi = 0.0f;
            int   W;

            /* Restrict the search to the note we are tracking. In string
             * mode we know the target outright, which is what makes weak
             * high strings behave; in chromatic mode we track the note
             * already locked and fall back to a full search when lost. */
            if (t->now_ms >= t->full_until_ms && t->lock_tau > 0.0f) {
                lo = t->lock_tau / TRACK_RATIO;
                hi = t->lock_tau * TRACK_RATIO;
            }

            /* six cycles of whatever we are tracking, within bounds */
            W = (t->lock_tau > 0.0f)
              ? (int)(t->lock_tau * (float)YIN_CYCLES + 0.5f)
              : YIN_WFIRST;
            if (W < YIN_WMIN) W = YIN_WMIN;
            if (W > YIN_WMAX) W = YIN_WMAX;

            t->job    = 1;
            t->job_tau = 1;
            t->job_W  = W;
            t->job_lo = lo;
            t->job_hi = hi;
        }
    }
    if (t->job == 1) {
        /* the whole job finishes within half a hop, whatever the block size */
        int budget = (int)(((double)YIN_TAUMAX * 2.0 * (double)nframes)
                           / ((double)HOP * (double)t->decim) + 0.999);
        int to;
        if (budget < 1) budget = 1;
        to = t->job_tau + budget;
        if (to > YIN_TAUMAX + 1) to = YIN_TAUMAX + 1;
        yin_diff_slice(t, t->job_W, t->job_tau, to);
        t->job_tau = to;
        if (t->job_tau > YIN_TAUMAX) t->job = 2;
    }

    /* The strobe overrides the coarse reading whenever the note is
     * genuinely in the band. The coarse stage keeps naming the note; the
     * drift of the residual phase says how far off it is, and that is a
     * far quieter number than a period measured afresh each time. */
    if (t->have_pitch && t->analysis_ran) {
        float df;
        if (strobe_read(t, &df) && t->st_f0 > 1.0f) {
            const float ratio = (t->st_f0 + df) / t->st_f0;
            if (ratio > 0.7f && ratio < 1.4f) {
                t->cents = 1200.0f * t_log2f(ratio);
                t->freq  = t->st_f0 + df;
                t->disp_level = level_from_cents(t->cents, t->disp_level);
            }
        }
    }

    if (cents_out) *cents_out = t->have_pitch ? t->cents : 0.0f;
    if (freq_out)  *freq_out  = t->have_pitch ? t->freq : 0.0f;

    /* ---- footswitch ---- */
    pressed = (ctl->step > 0.5f) ? 1 : 0;

    if (t->latching) {
        /* Assigned as a toggle rather than momentary: there is no release
         * to measure, so every change of the port is one short press.
         * The plugin therefore works whichever way the switch is set up,
         * which is better than asking for a setting we cannot enforce. */
        if (pressed != t->pressed) {
            t->pressed = pressed;
            t->led_force = 1;
            gesture_short(t);
        }
    } else if (pressed && !t->pressed) {
        t->pressed = 1;
        t->press_start_ms = t->now_ms;
        t->gesture_consumed = 0;
        t->hint_level = 0;
        t->led_force = 1;          /* firmware repaints LEDs on every press */
    } else if (pressed && t->pressed) {
        /* Nothing fires while the foot is down. The label says what the
         * release WILL do, so aiming for a window becomes reading one. */
        const uint64_t held = t->now_ms - t->press_start_ms;
        int lvl;
        if (held >= (uint64_t)LATCH_MS && !t->gesture_consumed) {
            t->latching = 1;
            t->gesture_consumed = 1;
            flash(t, "LATCH");
            gesture_short(t);
        }
        if      (held >= (uint64_t)CANCEL_MS) lvl = 3;   /* CANCEL */
        else if (held >= (uint64_t)MODE_MS)   lvl = 2;   /* MODE   */
        else if (held >= (uint64_t)long_ms && !t->mode_auto) lvl = 1; /* STRING */
        else                                  lvl = 0;   /* MUTE   */
        t->hint_level = lvl;
    } else if (!pressed && t->pressed) {
        const uint32_t held = (uint32_t)(t->now_ms - t->press_start_ms);
        t->pressed = 0;
        t->led_force = 1;

        t->pt_last = held;
        if (!t->pt_have || held < t->pt_min) t->pt_min = held;
        if (!t->pt_have || held > t->pt_max) t->pt_max = held;
        t->pt_have = 1;
        t->pt_cycle = 0;
        t->pt_cycle_ms = t->now_ms;


        if (!t->gesture_consumed) {
            switch (t->hint_level) {
            case 0:  gesture_short(t);  break;
            case 1:  gesture_medium(t); break;
            case 2:  gesture_mode(t);   break;
            default: break;             /* held past CANCEL: do nothing */
            }
        }
        /* the clear happens after the gesture that asked for it, so this
         * very press has already been timed */
        if (t->pt_reset_pending) {
            t->pt_reset_pending = 0;
            t->pt_min = 0; t->pt_max = 0; t->pt_last = 0; t->pt_have = 0;
        }
        t->hint_level = 0;
    }

    /* ---- display ---------------------------------------------------
     * The screen is a single serial link shared by every widget, so the
     * budget is counted for the WHOLE screen, not per surface. The main
     * footswitch is served first; the others take what is left. */
    if (t->probe == 2) {
        display_due = 1;               /* the point of that probe */
    } else {
        display_due = (t->now_ms - t->last_push_ms >= (uint64_t)DISPLAY_MS);
    }

    if (t->now_ms - t->last_flush_ms >= (uint64_t)CACHE_FLUSH_MS) {
        t->last_flush_ms = t->now_ms;
        forget_screen(t);              /* page changes leave stale text */
        display_due = 1;
    }

    if (screen_frozen(t)) {
        display_due = 0;               /* a message owns the whole screen */
    } else if (t->popup_until_ms != 0) {
        t->popup_until_ms = 0;         /* it just expired: rebuild it all */
        forget_screen(t);
        display_due = 1;
    }

    if (t->look == 2 && t->have_pitch && t->disp_level != 0) {
        float a = fabsf(t->cents);
        uint64_t step;
        if (a < 1.0f) a = 1.0f;
        step = (uint64_t)(900.0f / a);        /* one shift per this long */
        if (step < 70)  step = 70;            /* never faster than the eye */
        if (step > 700) step = 700;
        if (t->now_ms - t->strobe_step_ms >= step) {
            t->strobe_step_ms = t->now_ms;
            t->strobe_pos += (t->cents > 0.0f) ? 1 : -1;
        }
    }

    if (display_due) {
        int sent;
        t->last_push_ms = t->now_ms;

        /* --- main footswitch: name is the needle, value is the state --- */
        if (t->pressed && t->hint_level > 0) {
            /* Nothing is announced in the short zone: a prompt there would
             * appear at the start of EVERY press, long ones included, and
             * say MUTE when no mute is coming. The mute names itself once
             * it has happened, at the release. */
            static const char* kPrompt[4] = { "", "STRING", "MODE", "CANCEL" };
            strcpy(lab, kPrompt[t->hint_level & 3]);
        } else if (t->now_ms < t->flash_until_ms) {
            strcpy(lab, t->flash);
        } else {
            switch (t->probe) {
            case 1: probe_charset(t, lab); break;
            case 2: probe_rate(t, lab);    break;
            case 3: probe_press(t, lab);   break;
            default:
                if (t->mode_poly || t->poly_show) { build_poly_label(t, lab); break; }
                switch (t->look) {
                case 0:  build_tuner_label(t, lab);  break;
                case 2:  build_strobe_label(t, lab); break;
                case 3:  build_number_label(t, lab); break;
                case 4:  build_note_label(t, lab);   break;
                default: build_needle_label(t, lab); break;
                }
                break;
            }
        }
        ui_label(t, TUNER_SURF_MAIN, lab);

        if (t->muted)              ui_value(t, TUNER_SURF_MAIN, "MUTE");
        else if (t->probe != 0)    ui_value(t, TUNER_SURF_MAIN, "PROBE");
        else if (t->mode_poly || t->poly_show) ui_value(t, TUNER_SURF_MAIN, "POLY");
        else if (!t->have_pitch)   ui_value(t, TUNER_SURF_MAIN, "--");
        else                       ui_value(t, TUNER_SURF_MAIN, cents_text(t->cents));

        /* --- source contact --- */
        ui_label(t, TUNER_SURF_SOURCE, "SOURCE");
        ui_value(t, TUNER_SURF_SOURCE,
                 (t->source == 0) ? "IN 1" : ((t->source == 1) ? "IN 2" : "BOTH"));

        /* --- selector and its knob shaped twin: the roomy readout --- */
        build_encoder_view(t);

        sent = push_surface(t, TUNER_SURF_MAIN);
        if (sent == 0) {
            /* rotate through the quieter widgets so none of them starves */
            t->rot = (t->rot + 1) % 4;
            if (t->rot == 0)      sent = push_surface(t, TUNER_SURF_SOURCE);
            else if (t->rot == 1) sent = push_surface(t, TUNER_SURF_SEL);
            else if (t->rot == 2) sent = push_surface(t, TUNER_SURF_WHEEL);
            else                  sent = push_indicator(t);
        }
    }

    /* LED: mute first, then the tuning state; probes get blue */
    /* The LED lights only while muted, which is exactly while tuning, so
     * the fact it is lit says the sound is off and its colour is free to
     * carry the tuning. Colour = direction, blinking = still far away.
     * No brightness call: it would not stop a blink anyway. */
    /* BUILD10, the board's colours: red = the sound is cut, green = cut and in tune. Nothing else: the
     * direction is the display's job. */
    if (!t->muted) {
        want_led(t, TUNER_LED_OFF, 0, 0);
    } else if (t->probe != 0) {
        want_led(t, TUNER_LED_BLUE, 0, 0);
    } else if (t->mode_poly || t->poly_show) {
        want_led(t, (t->poly_any && t->poly_all_ok) ? TUNER_LED_GREEN : TUNER_LED_RED, 0, 0);
    } else {
        want_led(t, (t->have_pitch && t->disp_level == 0) ? TUNER_LED_GREEN : TUNER_LED_RED, 0, 0);
    }

    push_led(t);
}

/* ------------------------------------------------------------------ */
/* Introspection                                                       */
/* ------------------------------------------------------------------ */

const char* tuner_last_label(const TunerCore* t)
{ return t ? t->shown[TUNER_SURF_MAIN] : ""; }
const char* tuner_last_value(const TunerCore* t)
{ return t ? t->value_shown[TUNER_SURF_MAIN] : ""; }
int tuner_source(const TunerCore* t) { return t ? t->source : 0; }
int tuner_selection(const TunerCore* t)
{ return (!t || t->mode_auto) ? 0 : t->target + 1; }
int   tuner_is_muted(const TunerCore* t)     { return t ? t->muted : 0; }
int   tuner_latching(const TunerCore* t) { return t ? t->latching : 0; }
int   tuner_note_midi(const TunerCore* t)
{
    if (!t || !t->have_pitch) return 0;
    return t->mode_auto ? (int)(t->prev_ref_midi + 0.5f) : kTargetMidi[t->target];
}
int   tuner_mode_is_auto(const TunerCore* t) { return t ? t->mode_auto : 0; }
int   tuner_target_index(const TunerCore* t) { return t ? t->target : 0; }
float tuner_last_freq(const TunerCore* t)    { return t ? t->freq : 0.0f; }
uint32_t tuner_label_writes(const TunerCore* t) { return t ? t->label_writes : 0; }

void tuner_view(const TunerCore* t, TunerView* v)
{
    if (!v) return;
    memset(v, 0, sizeof(*v));
    if (!t) return;
    v->have_pitch = t->have_pitch;
    v->in_tune    = t->have_pitch && t->disp_level == 0;
    v->cents      = t->have_pitch ? t->cents : 0.0f;
    v->freq       = t->have_pitch ? t->freq : 0.0f;
    v->note_midi  = tuner_note_midi(t);
    v->mode_auto  = t->mode_auto;
    v->mode_poly  = t->mode_poly;
    v->look       = t->look;
    v->poly_show  = t->mode_poly || (t->mode_auto && t->poly_show);
    {
        int k;
        for (k = 0; k < 6; ++k) {
            v->poly_have[k]  = t->poly[k].have;
            v->poly_ok[k]    = t->poly[k].ok;
            v->poly_cents[k] = t->poly[k].have ? t->poly[k].cents : 0.0f;
        }
    }
    v->target     = t->target;
    v->muted      = t->muted;
    v->source     = t->source;
    v->hint       = (t->pressed && !t->latching) ? t->hint_level : 0;
    v->flash      = (t->now_ms < t->flash_until_ms && t->flash[0]) ? t->flash : NULL;
    v->probe      = t->probe;
    v->probe_text = t->label[TUNER_SURF_MAIN];
}

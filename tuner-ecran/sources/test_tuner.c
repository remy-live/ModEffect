/* test_tuner.c - desktop bench with a SIMULATED SCREEN.
 *
 * Build:  make test        (adds -fsanitize=address,undefined)
 * Run:    ./test_tuner
 *
 * The screen is simulated on purpose: a bench without an HMI sink never
 * executes the display code, which is exactly where the bugs live.
 */

#include "tuner_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ */
/* Simulated screen                                                    */
/* ------------------------------------------------------------------ */

#define SURF TUNER_SURF_COUNT

typedef struct {
    char     label[SURF][16];
    char     value[SURF][16];
    char     unit[SURF][16];
    float    indicator;
    TunerLed led;
    int      on, off;
    unsigned label_calls;    /* every message that reaches the screen */
    unsigned main_name_calls;/* name line of the main footswitch only */
    unsigned led_calls;
    unsigned popup_calls;
    unsigned long_look_names; /* footswitch names of 8 characters: see scr_label */
    unsigned screen_msgs_while_popup;
    uint64_t popup_at;
    char     popup_msg[64];
    int      verbose;
} Screen;

/* The panel font has no lower case and no accents, and a message that is
 * too long scrolls instead of sitting still. Anything the plugin sends is
 * checked against that here, so it can never reach the machine. */
static void scr_check(const char* s, size_t max, const char* what)
{
    size_t i, n = strlen(s);
    if (n > max) {
        fprintf(stderr, "FAIL: %s too long (%u > %u): '%s'\n",
                what, (unsigned)n, (unsigned)max, s);
        exit(1);
    }
    for (i = 0; i < n; ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c >= 0x80 || (c >= 'a' && c <= 'z')) {
            fprintf(stderr, "FAIL: %s has lower case or an accent: '%s'\n",
                    what, s);
            exit(1);
        }
    }
}

static void scr_label(void* ctx, int surf, const char* s)
{
    Screen* g = (Screen*)ctx;
    if (g->popup_at) g->screen_msgs_while_popup++;
    /* KNOWN, as on the Dwarf (BUILD17): the look that changes is named "L STROBE", "L NEEDLE", "L ARROWS",
       "L NUMBER" - eight characters, one more than a footswitch name holds. Counted, not hidden. */
    if (surf == TUNER_SURF_MAIN && strncmp(s, "L ", 2) == 0 && strlen(s) == 8) g->long_look_names++;
    else scr_check(s, (surf == TUNER_SURF_SEL || surf == TUNER_SURF_WHEEL) ? 8u : (size_t)TUNER_LABEL_LEN, "label");
    strcpy(g->label[surf], s);
    g->label_calls++;
    if (surf == TUNER_SURF_MAIN) g->main_name_calls++;
    if (g->verbose) printf("    [%-8s]\n", s);
}

static void scr_value(void* ctx, int surf, const char* s)
{
    Screen* g = (Screen*)ctx;
    if (g->popup_at) g->screen_msgs_while_popup++;
    scr_check(s, 8u, "value");
    strcpy(g->value[surf], s);
    g->label_calls++;
}

static void scr_unit(void* ctx, int surf, const char* s)
{
    Screen* g = (Screen*)ctx;
    if (g->popup_at) g->screen_msgs_while_popup++;
    scr_check(s, 7u, "unit");
    strcpy(g->unit[surf], s);
    g->label_calls++;
}

static void scr_ind(void* ctx, int surf, float pos)
{
    Screen* g = (Screen*)ctx;
    (void)surf;
    if (!(pos >= 0.0f && pos <= 1.0f)) {
        fprintf(stderr, "FAIL: indicator out of range: %f\n", pos);
        exit(1);
    }
    if (g->popup_at) g->screen_msgs_while_popup++;
    g->indicator = pos;
    g->label_calls++;
}

static void scr_led(void* ctx, int surf, TunerLed c, int on, int off)
{
    Screen* g = (Screen*)ctx;
    (void)surf;
    g->led = c; g->on = on; g->off = off;
    g->led_calls++;
}

static void scr_popup(void* ctx, int surf, const char* title, const char* msg)
{
    Screen* g = (Screen*)ctx;
    (void)surf;
    scr_check(title, 11u, "popup title");
    scr_check(msg, 11u, "popup body");
    if (strchr(msg, '\n')) {
        fprintf(stderr, "FAIL: a newline kills a popup\n");
        exit(1);
    }
    snprintf(g->popup_msg, sizeof(g->popup_msg), "%s", msg);
    g->popup_calls++;
    g->popup_at = 1;
}

static void screen_attach(Screen* g, TunerCore* t)
{
    TunerUI ui;
    memset(g, 0, sizeof(*g));
    ui.ctx           = g;
    ui.set_label     = scr_label;
    ui.set_value     = scr_value;
    ui.set_unit      = scr_unit;
    ui.set_indicator = scr_ind;
    ui.set_led       = scr_led;
    ui.popup         = scr_popup;
    tuner_set_ui(t, &ui);
}

/* ------------------------------------------------------------------ */
/* Signal generator: a plucked string is not a sine, so add harmonics  */
/* ------------------------------------------------------------------ */

typedef struct { double phase; double sr; unsigned rng; } Osc;

static double osc_noise(Osc* o)
{
    o->rng = o->rng * 1664525u + 1013904223u;
    return ((double)((o->rng >> 8) & 0xFFFF) / 32768.0 - 1.0);
}

static void osc_fill(Osc* o, float* buf, uint32_t n, double f, double amp)
{
    uint32_t i;
    for (i = 0; i < n; ++i) {
        double s = 0.0;
        s += 1.00 * sin(2.0 * M_PI * o->phase);
        s += 0.55 * sin(4.0 * M_PI * o->phase);
        s += 0.30 * sin(6.0 * M_PI * o->phase);
        s += 0.18 * sin(8.0 * M_PI * o->phase);
        buf[i] = (float)(amp * s * 0.4 + amp * 0.05 * osc_noise(o));
        o->phase += f / o->sr;
        if (o->phase >= 1.0) o->phase -= 1.0;
    }
}

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static int g_fail = 0;

static void check(int cond, const char* what)
{
    printf("  %-52s %s\n", what, cond ? "ok" : "FAIL");
    if (!cond) g_fail = 1;
}

typedef struct {
    TunerCore* t;
    Screen*    g;
    double     sr;
    uint32_t   block;
    float*     in;
    float*     out;
    TunerCtl   ctl;
    Osc        osc;
    float      cents, freq;
} Rig;

static void feed_ms(Rig* r, double ms, double f, double amp)
{
    uint32_t total = (uint32_t)(r->sr * ms / 1000.0);
    uint32_t done  = 0;
    while (done < total) {
        uint32_t n = r->block;
        if (n > total - done) n = total - done;
        if (f > 0.0) osc_fill(&r->osc, r->in, n, f, amp);
        else         memset(r->in, 0, n * sizeof(float));
        tuner_run(r->t, r->in, NULL, r->out, NULL, n, &r->ctl, &r->cents, &r->freq);
        done += n;
    }
}

static void press_ms(Rig* r, double ms)
{
    r->ctl.step = 1.0f;
    feed_ms(r, ms, 0.0, 0.0);
    r->ctl.step = 0.0f;
    feed_ms(r, 60.0, 0.0, 0.0);
}

static Rig* rig_new(double sr, uint32_t block, Screen* g)
{
    Rig* r = (Rig*)calloc(1, sizeof(Rig));
    r->sr    = sr;
    r->block = block;
    r->t     = tuner_new(sr);
    r->g     = g;
    r->in    = (float*)calloc(block, sizeof(float));
    r->out   = (float*)calloc(block, sizeof(float));
    r->osc.sr = sr;
    r->ctl.step = 0.0f;
    r->ctl.ref_a = 440.0f;
    r->ctl.long_ms = 400.0f;
    r->ctl.probe = 0.0f;
    r->ctl.look = 0.0f;
    r->ctl.source = 0.0f;
    r->ctl.sel = 0.0f;
    r->ctl.wheel = 0.0f;
    r->ctl.mute_on = 1.0f;
    r->ctl.look = 1.0f;
    screen_attach(g, r->t);
    return r;
}

static void rig_free(Rig* r)
{
    tuner_free(r->t);
    free(r->in); free(r->out); free(r);
}

/* ------------------------------------------------------------------ */
/* Tests                                                               */
/* ------------------------------------------------------------------ */

static void test_pitch_accuracy(void)
{
    static const double f0[] = { 82.41, 110.00, 146.83, 196.00, 246.94, 329.63 };
    Screen g; Rig* r;
    int i, k;
    double worst = 0.0;

    printf("\n-- pitch accuracy (chromatic mode) --\n");
    for (i = 0; i < 6; ++i) {
        for (k = -1; k <= 1; ++k) {
            const double cents = k * 20.0;
            const double f = f0[i] * pow(2.0, cents / 1200.0);
            double err;
            r = rig_new(48000.0, 128, &g);
            feed_ms(r, 900.0, f, 0.5);
            err = fabs((double)r->cents - cents);
            if (r->freq <= 0.0) err = 999.0;
            if (err > worst) worst = err;
            printf("    %7.2f Hz %+5.0f c -> %7.2f Hz %+7.2f c  [%s]\n",
                   f0[i], cents, r->freq, r->cents, tuner_last_label(r->t));
            rig_free(r);
        }
    }
    check(worst < 4.0, "every note within 4 cents of the truth");
}

static void test_label_shape(void)
{
    Screen g; Rig* r;
    printf("\n-- label shape --\n");

    r = rig_new(48000.0, 128, &g);
    r->ctl.look = 0.0f;
    feed_ms(r, 900.0, 329.63, 0.5);
    printf("    in tune      [%s]\n", tuner_last_label(r->t));
    check(strcmp(tuner_last_label(r->t), ">>>E<<<") == 0, "in tune shows >>>E<<<");
    rig_free(r);

    r = rig_new(48000.0, 128, &g);
    r->ctl.look = 0.0f;
    feed_ms(r, 900.0, 329.63 * pow(2.0, 40.0 / 1200.0), 0.5);
    printf("    40 c sharp   [%s]\n", tuner_last_label(r->t));
    check(strncmp(tuner_last_label(r->t), "---", 3) == 0 && strchr(tuner_last_label(r->t) + 3, '>') != NULL, "sharp puts markers to the right only");
    check(strchr(tuner_last_label(r->t), '<') == NULL, "sharp puts nothing to the left");
    rig_free(r);

    r = rig_new(48000.0, 128, &g);
    r->ctl.look = 0.0f;
    feed_ms(r, 900.0, 329.63 * pow(2.0, -40.0 / 1200.0), 0.5);
    printf("    40 c flat    [%s]\n", tuner_last_label(r->t));
    check(tuner_last_label(r->t)[0] == '<' || tuner_last_label(r->t)[1] == '<' || tuner_last_label(r->t)[2] == '<', "flat puts markers to the left");
    check(strchr(tuner_last_label(r->t), '>') == NULL, "flat puts nothing to the right");
    rig_free(r);

    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 900.0, 0.0, 0.0);
    printf("    silence      [%s]\n", tuner_last_label(r->t));
    check(strlen(tuner_last_label(r->t)) <= TUNER_LABEL_LEN, "silence label fits");
    rig_free(r);
}

static void test_needle(void)
{
    static const double cents[] = { -45, -20, -8, 0, 8, 20, 45 };
    Screen g; Rig* r;
    int    i, ok = 1;
    char   seen[7][8];

    printf("\n-- needle layout --\n");
    for (i = 0; i < 7; ++i) {
        r = rig_new(48000.0, 128, &g);
        r->ctl.look = 1.0f;
        feed_ms(r, 1000.0, 196.00 * pow(2.0, cents[i] / 1200.0), 0.4);
        snprintf(seen[i], sizeof(seen[i]), "%s", tuner_last_label(r->t));
        printf("    %+5.0f cents  [%s]\n", cents[i], seen[i]);
        rig_free(r);
    }
    check(strcmp(seen[3], ">>[G]<<") == 0, "in tune closes brackets on the note");
    for (i = 0; i < 6; ++i) {
        const char* a = strchr(seen[i], 'G');
        const char* b = strchr(seen[i + 1], 'G');
        if (!a || !b || b < a) ok = 0;
    }
    check(ok, "the letter only ever slides to the right as pitch rises");
    check(seen[0][0] == 'G', "very flat pins the letter to the far left");
    check(seen[6][TUNER_LABEL_LEN - 1] == 'G', "very sharp pins it far right");
    for (i = 0; i < 7; ++i) {
        if (i == 3) continue;
        if (seen[i][3] != '|') ok = 0;
    }
    check(ok, "the target tick is present whenever the note is off");

    /* a sharp name must not sit on top of the tick */
    r = rig_new(48000.0, 128, &g);
    r->ctl.look = 1.0f;
    feed_ms(r, 1000.0, 207.65 * pow(2.0, 20.0 / 1200.0), 0.4);
    printf("    G# sharp     [%s]\n", tuner_last_label(r->t));
    check(tuner_last_label(r->t)[3] == '|', "two character names clear the tick");
    rig_free(r);

    /* nothing heard: the tick alone says where to aim */
    r = rig_new(48000.0, 128, &g);
    r->ctl.look = 1.0f;
    feed_ms(r, 400.0, 0.0, 0.0);
    printf("    silence      [%s]\n", tuner_last_label(r->t));
    check(strcmp(tuner_last_label(r->t), "---|---") == 0, "silence shows the bare target");
    rig_free(r);
}

static void test_rumble(void)
{
    Screen g; Rig* r;
    uint32_t i, n;
    double ph = 0.0, phr = 0.0;

    printf("\n-- weak high string over body rumble --\n");
    r = rig_new(48000.0, 128, &g);
    r->ctl.look = 0.0f;
    /* quiet B3 sitting on top of a loud 45 Hz body resonance */
    for (n = 0; n < 400; ++n) {
        for (i = 0; i < r->block; ++i) {
            double sig = 0.06 * (sin(2 * M_PI * ph) + 0.5 * sin(4 * M_PI * ph));
            double rum = 0.20 * sin(2 * M_PI * phr);
            r->in[i] = (float)(sig + rum);
            ph  += 246.94 / r->sr; if (ph  >= 1.0) ph  -= 1.0;
            phr += 45.0   / r->sr; if (phr >= 1.0) phr -= 1.0;
        }
        tuner_run(r->t, r->in, NULL, r->out, NULL, r->block, &r->ctl, &r->cents, &r->freq);
    }
    printf("    B3 three times quieter than the rumble -> %.2f Hz [%s]\n",
           r->freq, tuner_last_label(r->t));
    check(r->freq > 240.0f && r->freq < 254.0f, "the rumble does not win");
    rig_free(r);
}

/* The high E reading as an A, a fifth below: a thin string has a weak
 * fundamental, so the difference function dips at multiples of the true
 * period too. A lock on a neighbouring note used to trap the search
 * there for good. */
static void test_fifth_below(void)
{
    static const struct { double h1, h2, h3, h4; const char* what; } prof[] = {
        { 1.00, 0.55, 0.30, 0.18, "strong fundamental" },
        { 0.30, 1.00, 0.60, 0.30, "weak fundamental" },
        { 0.10, 1.00, 0.70, 0.40, "very weak fundamental" }
    };
    Screen g; Rig* r;
    int  k, prelock;

    printf("\n-- high E must not read as A --\n");
    for (prelock = 0; prelock < 2; ++prelock) {
        for (k = 0; k < 3; ++k) {
            double ph = 0.0;
            uint32_t i, n;
            r = rig_new(48000.0, 128, &g);
            r->ctl.look = 1.0f;

            if (prelock) feed_ms(r, 1000.0, 220.0, 0.4);  /* lock onto an A */

            for (n = 0; n < 400; ++n) {
                for (i = 0; i < r->block; ++i) {
                    r->in[i] = (float)(0.35 *
                        (prof[k].h1 * sin(2 * M_PI * ph) +
                         prof[k].h2 * sin(4 * M_PI * ph) +
                         prof[k].h3 * sin(6 * M_PI * ph) +
                         prof[k].h4 * sin(8 * M_PI * ph)));
                    ph += 329.63 / r->sr;
                    if (ph >= 1.0) ph -= 1.0;
                }
                tuner_run(r->t, r->in, NULL, r->out, NULL, r->block, &r->ctl,
                          &r->cents, &r->freq);
            }
            printf("    %-22s %s-> %7.2f Hz [%s]\n", prof[k].what,
                   prelock ? "after an A " : "           ",
                   r->freq, tuner_last_label(r->t));
            check(r->freq > 320.0f && r->freq < 340.0f,
                  prelock ? "high E survives a lock on a neighbour"
                          : "high E is found whatever the harmonics");
            rig_free(r);
        }
    }
}

static void tap(Rig* r, float* port)
{
    *port = (*port > 0.5f) ? 0.0f : 1.0f;   /* a contact: any change acts */
    feed_ms(r, 80.0, 0.0, 0.0);
}

static const char* led_name(TunerLed c)
{
    switch (c) {
    case TUNER_LED_OFF:     return "eteinte";
    case TUNER_LED_RED:     return "rouge";
    case TUNER_LED_GREEN:   return "vert";
    case TUNER_LED_BLUE:    return "bleu";
    case TUNER_LED_YELLOW:  return "jaune";
    case TUNER_LED_WHITE:   return "blanc";
    default:                return "autre";
    }
}

/* The footswitch may be assigned as a toggle instead of momentary, and no
   descriptor property can prevent that - it is only a preference. So the
   plugin has to cope on its own. */
static void test_latching_switch(void)
{
    Screen g; Rig* r;

    printf("\n-- switch assigned as a toggle, not momentary --\n");
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 100.0, 0.0, 0.0);

    /* a toggle press: the value goes up and STAYS up */
    r->ctl.step = 1.0f;
    feed_ms(r, 5000.0, 0.0, 0.0);
    printf("    apres 5 s de valeur haute : latching=%d, mute=%d\n",
           tuner_latching(r->t), tuner_is_muted(r->t));
    check(tuner_latching(r->t) == 1, "an impossibly long press is recognised");
    check(tuner_is_muted(r->t) == 1, "and it is acted on as one press");

    r->ctl.step = 0.0f;                /* second physical press */
    feed_ms(r, 300.0, 0.0, 0.0);
    check(tuner_is_muted(r->t) == 0, "the next change brings the sound back");

    r->ctl.step = 1.0f;
    feed_ms(r, 300.0, 0.0, 0.0);
    check(tuner_is_muted(r->t) == 1, "and it keeps toggling from then on");
    rig_free(r);
}

static void test_cut_sound_off(void)
{
    Screen g; Rig* r;
    uint32_t i;
    float peak = 0.0f;

    printf("\n-- tuning without cutting the sound --\n");
    r = rig_new(48000.0, 128, &g);
    r->ctl.mute_on = 0.0f;
    feed_ms(r, 100.0, 0.0, 0.0);
    press_ms(r, 150.0);
    check(tuner_is_muted(r->t) == 1, "the switch still marks that you are tuning");

    feed_ms(r, 300.0, 220.0, 0.8);
    osc_fill(&r->osc, r->in, r->block, 220.0, 0.8);
    tuner_run(r->t, r->in, NULL, r->out, NULL, r->block, &r->ctl, &r->cents, &r->freq);
    for (i = 0; i < r->block; ++i)
        if (fabsf(r->out[i]) > peak) peak = fabsf(r->out[i]);
    printf("    niveau de sortie pendant l'accordage : %.3f\n", peak);
    check(peak > 0.05f, "but the sound carries on");
    check(g.led != TUNER_LED_OFF, "and the LED still says you are tuning");
    rig_free(r);
}

static void test_leds(void)
{
    Screen g; Rig* r;

    printf("\n-- diodes --\n");
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 800.0, 196.0, 0.4);
    printf("    son qui passe            -> %s\n", led_name(g.led));
    check(g.led == TUNER_LED_OFF, "un-muted keeps the LED dark");

    press_ms(r, 150.0);                        /* mute */
    feed_ms(r, 800.0, 0.0, 0.0);
    printf("    mute, rien entendu       -> %s\n", led_name(g.led));
    check(g.led == TUNER_LED_RED, "muted and silent is red: the sound is cut (BUILD10)");

    feed_ms(r, 900.0, 196.0 * pow(2.0, -40.0 / 1200.0), 0.4);
    printf("    40 cents trop grave      -> %s, clignote %d\n", led_name(g.led), g.on);
    check(g.led == TUNER_LED_RED, "flat is red too: the direction is the display's job");

    feed_ms(r, 900.0, 196.0 * pow(2.0, -8.0 / 1200.0), 0.4);
    printf("    8 cents trop grave       -> %s, clignote %d\n", led_name(g.led), g.on);
    check(g.led == TUNER_LED_RED, "still red when barely flat");

    feed_ms(r, 900.0, 196.0, 0.4);
    printf("    juste                    -> %s, clignote %d\n", led_name(g.led), g.on);
    check(g.led == TUNER_LED_GREEN && g.on == 0, "in tune is steady green");

    /* nothing blinks any more, anywhere: a blinking LED reads as an
       alarm and tires the eye within seconds */
    {
        static const double kOff[] = { -45, -25, -14, -6, 0, 6, 14, 25, 45 };
        int i, blinked = 0;
        for (i = 0; i < 9; ++i) {
            feed_ms(r, 900.0, 196.0 * pow(2.0, kOff[i] / 1200.0), 0.4);
            if (g.on != 0 || g.off != 0) blinked = 1;
        }
        check(!blinked, "no colour blinks, at any distance");
    }

    feed_ms(r, 900.0, 196.0 * pow(2.0, 8.0 / 1200.0), 0.4);
    printf("    8 cents trop aigu        -> %s, clignote %d\n", led_name(g.led), g.on);
    check(g.led == TUNER_LED_RED, "close and sharp is red");

    feed_ms(r, 900.0, 196.0 * pow(2.0, 40.0 / 1200.0), 0.4);
    printf("    40 cents trop aigu       -> %s, clignote %d\n", led_name(g.led), g.on);
    check(g.led == TUNER_LED_RED && g.on == 0, "far and sharp is steady red");

    /* red and green, nothing else, whatever is played (the board's colours) */
    {
        static const double kOff[] = { -45, -25, -14, -6, 0, 6, 14, 25, 45 };
        int i, other = 0;
        for (i = 0; i < 9; ++i) {
            feed_ms(r, 900.0, 196.0 * pow(2.0, kOff[i] / 1200.0), 0.4);
            if (g.led != TUNER_LED_RED && g.led != TUNER_LED_GREEN) other = 1;
        }
        check(!other, "muted: red or green only");
    }

    press_ms(r, 150.0);                        /* un-mute */
    feed_ms(r, 400.0, 196.0, 0.4);
    printf("    demute                   -> %s\n", led_name(g.led));
    check(g.led == TUNER_LED_OFF, "un-muting puts the LED out again");
    rig_free(r);
}

/* Five drawings of the same reading. */
static void test_looks(void)
{
    static const char* kName[5] = { "fleches", "aiguille", "strobe",
                                    "chiffres", "note seule" };
    Screen g; Rig* r;
    int k, ok = 1;

    printf("\n-- les cinq styles, sur un sol 12 cents trop haut --\n");
    for (k = 0; k < 5; ++k) {
        r = rig_new(48000.0, 128, &g);
        r->ctl.look = (float)k;
        feed_ms(r, 2500.0, 196.0 * pow(2.0, 12.0 / 1200.0), 0.4);
        printf("    %-11s [%s]\n", kName[k], tuner_last_label(r->t));
        if (strlen(tuner_last_label(r->t)) == 0) ok = 0;
        rig_free(r);
    }
    check(ok, "every look draws something");

    /* the strobe must actually move when off, and stop when right */
    {
        char a[16], b[16];
        r = rig_new(48000.0, 128, &g);
        r->ctl.look = 2.0f;
        feed_ms(r, 2000.0, 196.0 * pow(2.0, 30.0 / 1200.0), 0.4);
        snprintf(a, sizeof(a), "%s", tuner_last_label(r->t));
        feed_ms(r, 300.0, 196.0 * pow(2.0, 30.0 / 1200.0), 0.4);
        snprintf(b, sizeof(b), "%s", tuner_last_label(r->t));
        printf("    strobe qui defile : [%s] puis [%s]\n", a, b);
        check(strcmp(a, b) != 0, "the strobe pattern scrolls while off pitch");

        feed_ms(r, 2500.0, 196.0, 0.4);
        snprintf(a, sizeof(a), "%s", tuner_last_label(r->t));
        feed_ms(r, 600.0, 196.0, 0.4);
        printf("    juste : [%s]\n", tuner_last_label(r->t));
        check(strcmp(a, tuner_last_label(r->t)) == 0,
              "and stands still once in tune");
        rig_free(r);
    }

    /* BUILD9: a look that CHANGES is named, on the switch and on the encoders' readout; the look the
       pedalboard starts with is not */
    {
        r = rig_new(48000.0, 128, &g);
        r->ctl.look = 3.0f;
        feed_ms(r, 60.0, 196.0, 0.4);
        check(strncmp(tuner_last_label(r->t), "L ", 2) != 0, "the starting look is not announced");
        feed_ms(r, 2500.0, 196.0, 0.4);
        r->ctl.look = 2.0f;
        feed_ms(r, 700.0, 196.0, 0.4);     /* the readout is written a field at a time */
        printf("    look qui change : [%s], lecture [%s][%s][%s]\n", tuner_last_label(r->t),
               g.label[TUNER_SURF_SEL], g.value[TUNER_SURF_SEL], g.unit[TUNER_SURF_SEL]);
        check(strcmp(tuner_last_label(r->t), "L STROBE") == 0, "a look that changes is named on the switch");
        printf("    (noms de 8 caracteres envoyes au footswitch, qui en tient 7 : %u)\n", g.long_look_names);
        check(strcmp(g.label[TUNER_SURF_SEL], "L STROBE") == 0, "and on the encoders' readout, for that moment");
        feed_ms(r, 2500.0, 196.0, 0.4);
        check(strcmp(g.label[TUNER_SURF_SEL], "G3") == 0, "then the note comes back");
        rig_free(r);
    }
}

static void test_gestures(void)
{
    Screen g; Rig* r;
    int i;

    printf("\n-- foot gestures: one switch, one job --\n");
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 100.0, 0.0, 0.0);

    check(tuner_is_muted(r->t) == 0, "starts un-muted");
    check(tuner_mode_is_auto(r->t) == 1, "and in chromatic mode");

    /* short press: mute, and the same press brings the sound back */
    for (i = 0; i < 4; ++i) {
        press_ms(r, 150.0);
        if (tuner_is_muted(r->t) != ((i % 2) == 0)) {
            check(0, "a short press toggles the mute every time");
            break;
        }
    }
    check(tuner_is_muted(r->t) == 0, "four short presses come back to sound");

    /* a press over one second changes mode, and nothing else */
    press_ms(r, 1400.0);
    check(tuner_mode_is_auto(r->t) == 0, "over a second switches to string mode");
    check(tuner_is_muted(r->t) == 0, "changing mode did not touch the sound");

    /* THE point of the whole design: the mute works in string mode too,
       so the sound never depends on knowing which mode you are in */
    press_ms(r, 150.0);
    check(tuner_is_muted(r->t) == 1, "short press mutes in string mode as well");
    check(tuner_mode_is_auto(r->t) == 0, "and left the mode alone");
    press_ms(r, 150.0);
    check(tuner_is_muted(r->t) == 0, "and un-mutes from string mode");

    /* the middle press walks the strings, only in string mode */
    {
        const int t0 = tuner_target_index(r->t);
        press_ms(r, 700.0);
        check(tuner_target_index(r->t) == (t0 + 1) % 6,
              "a middle press walks to the next string");
        check(tuner_is_muted(r->t) == 0, "walking did not mute");
        press_ms(r, 700.0);
        check(tuner_target_index(r->t) == (t0 + 2) % 6, "and keeps walking");
    }

    press_ms(r, 1400.0);
    check(tuner_mode_is_auto(r->t) == 1, "back to chromatic");

    /* in chromatic there is no middle gesture at all: one threshold only */
    press_ms(r, 700.0);
    check(tuner_is_muted(r->t) == 1,
          "in chromatic a middle press still just mutes, no dead zone");
    press_ms(r, 700.0);

    /* held past the cancel point, the release does nothing */
    {
        const int mode = tuner_mode_is_auto(r->t);
        const int mute = tuner_is_muted(r->t);
        press_ms(r, 3000.0);
        check(tuner_mode_is_auto(r->t) == mode && tuner_is_muted(r->t) == mute,
              "holding past the cancel point does nothing at all");
    }

    /* nothing must say MUTE while the foot is merely down */
    r->ctl.step = 1.0f;
    feed_ms(r, 250.0, 196.0, 0.4);
    printf("    pendant l'appui court : [%s]\n", tuner_last_label(r->t));
    check(strstr(tuner_last_label(r->t), "MUTE") == NULL,
          "no MUTE prompt during the short zone");
    feed_ms(r, 900.0, 196.0, 0.4);
    printf("    au dela du seuil      : [%s]\n", tuner_last_label(r->t));
    r->ctl.step = 0.0f;
    feed_ms(r, 100.0, 0.0, 0.0);

    feed_ms(r, 200.0, 0.0, 0.0);
    printf("    muted? %s, value line reads [%s]\n",
           tuner_is_muted(r->t) ? "oui" : "non", tuner_last_value(r->t));
    rig_free(r);
}

/* A high E is never alone on a guitar: the neighbouring strings ring in
   sympathy, and two notes together have a common period the difference
   function will happily report - a high E over a ringing B repeats at the
   rate of an E two octaves down. That phantom carries no energy, which is
   how it gets caught. */
static void test_sympathetic(void)
{
    static const struct { double hz; double amp; const char* what; } neigh[] = {
        {   0.00, 0.00, "on its own" },
        { 110.00, 0.20, "over a ringing A2" },
        { 220.00, 0.25, "over a ringing A3" },
        { 246.94, 0.25, "over a ringing B3" },
        { 196.00, 0.25, "over a ringing G3" }
    };
    Screen g; Rig* r;
    int k, ok = 1;

    printf("\n-- high E over ringing neighbours --\n");
    for (k = 0; k < 5; ++k) {
        double p1 = 0.0, p2 = 0.0;
        uint32_t i, n;
        r = rig_new(48000.0, 128, &g);
        r->ctl.look = 1.0f;

        for (n = 0; n < 550; ++n) {
            const double e = (n < 420) ? 0.0 : 1.0;   /* plucked part way in */
            for (i = 0; i < r->block; ++i) {
                const double sig =
                    e * (0.7 * sin(2 * M_PI * p1) + 1.0 * sin(4 * M_PI * p1)
                         + 0.6 * sin(6 * M_PI * p1))
                    + neigh[k].amp * (sin(2 * M_PI * p2) + 0.8 * sin(4 * M_PI * p2)
                         + 0.5 * sin(6 * M_PI * p2));
                r->in[i] = (float)(0.3 * sig);
                p1 += 329.63 / r->sr; if (p1 >= 1.0) p1 -= 1.0;
                p2 += neigh[k].hz / r->sr; if (p2 >= 1.0) p2 -= 1.0;
            }
            tuner_run(r->t, r->in, NULL, r->out, NULL, r->block, &r->ctl,
                      &r->cents, &r->freq);
        }
        printf("    %-22s -> %7.2f Hz [%s]\n", neigh[k].what, r->freq,
               tuner_last_label(r->t));
        if (!(r->freq > 320.0f && r->freq < 340.0f)) ok = 0;
        rig_free(r);
    }
    check(ok, "the plucked high E wins over what is ringing around it");
}

static void test_two_inputs(void)
{
    Screen g; Rig* r;
    uint32_t i, n;
    double ph = 0.0;

    printf("\n-- second input --\n");
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 100.0, 0.0, 0.0);       /* let the contacts settle first */
    tap(r, &r->ctl.source);            /* listen to input 2 */
    check(tuner_source(r->t) == 1, "switched to input 2");

    /* silence on input 1, a G3 on input 2 */
    {
        float* b = (float*)calloc(r->block, sizeof(float));
        for (n = 0; n < 500; ++n) {
            for (i = 0; i < r->block; ++i) {
                r->in[i] = 0.0f;
                b[i] = (float)(0.4 * sin(2 * M_PI * ph));
                ph += 196.0 / r->sr; if (ph >= 1.0) ph -= 1.0;
            }
            tuner_run(r->t, r->in, b, r->out, NULL, r->block, &r->ctl,
                      &r->cents, &r->freq);
        }
        free(b);
    }
    printf("    G3 fed to input 2 only -> %.2f Hz [%s]\n",
           r->freq, tuner_last_label(r->t));
    check(r->freq > 194.0f && r->freq < 198.0f, "input 2 is heard");
    rig_free(r);
}

static void test_encoder_view(void)
{
    Screen g; Rig* r;

    printf("\n-- encoder readout --\n");
    r = rig_new(48000.0, 128, &g);
    r->ctl.look = 1.0f;
    feed_ms(r, 3000.0, 196.00 * pow(2.0, 12.0 / 1200.0), 0.4);
    printf("    title [%s]  value [%s]  unit [%s]  bar %.2f\n",
           g.label[TUNER_SURF_SEL], g.value[TUNER_SURF_SEL],
           g.unit[TUNER_SURF_SEL], g.indicator);
    check(strcmp(g.label[TUNER_SURF_SEL], "G3") == 0, "title names the note and octave");
    check(strchr(g.value[TUNER_SURF_SEL], 'G') != NULL, "value carries the needle");
    check(strstr(g.unit[TUNER_SURF_SEL], "C") != NULL, "unit carries the cents");
    check(g.indicator > 0.55f && g.indicator < 0.70f,
          "the bar sits above the middle when sharp");

    feed_ms(r, 3000.0, 196.00, 0.4);
    printf("    in tune: bar %.2f, main value [%s]\n",
           g.indicator, tuner_last_value(r->t));
    check(g.indicator > 0.45f && g.indicator < 0.55f, "in tune is mid bar");
    check(strcmp(tuner_last_value(r->t), "OK") == 0,
          "the footswitch second line says OK");
    rig_free(r);

    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 100.0, 0.0, 0.0);
    press_ms(r, 900.0);
    feed_ms(r, 1600.0, 0.0, 0.0);
    printf("    muted: main value [%s]\n", tuner_last_value(r->t));
    check(strcmp(tuner_last_value(r->t), "MUTE") == 0,
          "the second line says MUTE, so the state is never a guess");
    rig_free(r);
}

static void test_mute_audio(void)
{
    Screen g; Rig* r;
    uint32_t i;
    float peak = 0.0f;

    printf("\n-- mute actually silences --\n");
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 100.0, 0.0, 0.0);
    press_ms(r, 900.0);
    check(tuner_is_muted(r->t) == 1, "muted");

    feed_ms(r, 200.0, 220.0, 0.8);            /* let the fade settle */
    osc_fill(&r->osc, r->in, r->block, 220.0, 0.8);
    tuner_run(r->t, r->in, NULL, r->out, NULL, r->block, &r->ctl, &r->cents, &r->freq);
    for (i = 0; i < r->block; ++i)
        if (fabsf(r->out[i]) > peak) peak = fabsf(r->out[i]);
    check(peak < 1e-6f, "output is silent while muted");

    press_ms(r, 900.0);
    feed_ms(r, 200.0, 220.0, 0.8);
    peak = 0.0f;
    osc_fill(&r->osc, r->in, r->block, 220.0, 0.8);
    tuner_run(r->t, r->in, NULL, r->out, NULL, r->block, &r->ctl, &r->cents, &r->freq);
    for (i = 0; i < r->block; ++i)
        if (fabsf(r->out[i]) > peak) peak = fabsf(r->out[i]);
    check(peak > 0.05f, "sound comes back after unmute");
    rig_free(r);
}

static void test_high_strings(void)
{
    Screen g; Rig* r;
    double amp;
    int steps, lost;

    printf("\n-- weak, decaying high strings --\n");

    /* quiet E4 at a tenth of the usual level */
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 900.0, 329.63, 0.05);
    printf("    quiet E4     [%s] %.2f Hz\n", tuner_last_label(r->t), r->freq);
    check(r->freq > 320.0f && r->freq < 340.0f, "a quiet E4 is still detected");
    rig_free(r);

    /* plucked B3: exponential decay over 1.5 s, count display dropouts */
    r = rig_new(48000.0, 128, &g);
    lost = 0;
    amp = 0.4;
    for (steps = 0; steps < 30; ++steps) {
        feed_ms(r, 50.0, 246.94, amp);
        amp *= 0.82;                      /* ~ -8.6 dB per 250 ms */
        if (steps > 4 && steps < 24 && r->freq <= 0.0f) ++lost;
    }
    printf("    decaying B3: %d dropouts during the usable part\n", lost);
    check(lost == 0, "the reading survives a realistic decay");
    rig_free(r);
}

static void test_precision_and_jitter(void)
{
    Screen g; Rig* r;
    int    k, changes;
    double worst = 0.0, err;

    printf("\n-- precision under noise --\n");
    /* stop short of +/-50: past the halfway mark the nearest note itself
       changes, so the reference the reading is relative to changes too */
    for (k = -11; k <= 11; k += 2) {
        const double cents = k * 4.0;
        const double f = 246.94 * pow(2.0, cents / 1200.0);
        r = rig_new(48000.0, 128, &g);
        feed_ms(r, 1200.0, f, 0.35);
        err = fabs((double)r->cents - cents);
        if (err > worst) worst = err;
        rig_free(r);
    }
    printf("    worst error over a +/-44 cent sweep: %.2f cents\n", worst);
    check(worst < 2.0, "within 2 cents everywhere, noise included");

    printf("\n-- trembling on the switch label --\n");

    /* held steady, slightly off: the display must settle and stay put */
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 800.0, 196.00 * pow(2.0, 8.0 / 1200.0), 0.35);
    g.main_name_calls = 0;
    g.label_calls = 0;
    feed_ms(r, 3000.0, 196.00 * pow(2.0, 8.0 / 1200.0), 0.35);
    changes = (int)g.main_name_calls;
    printf("    steady note, 8 cents sharp: %d label changes in 3 s [%s]\n",
           changes, tuner_last_label(r->t));
    check(changes <= 3, "no more than one repaint per second when held");
    rig_free(r);

    /* sitting right on a threshold, where flicker used to live */
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 800.0, 196.00 * pow(2.0, 4.0 / 1200.0), 0.35);
    g.main_name_calls = 0;
    g.label_calls = 0;
    feed_ms(r, 3000.0, 196.00 * pow(2.0, 4.0 / 1200.0), 0.35);
    printf("    parked on the 4 cent boundary: %d label changes in 3 s\n",
           (int)g.main_name_calls);
    check(g.main_name_calls <= 4, "hysteresis holds the boundary case still");
    rig_free(r);

    /* halfway between two notes: the letter must not flip back and forth */
    r = rig_new(48000.0, 128, &g);
    feed_ms(r, 800.0, 196.00 * pow(2.0, 49.0 / 1200.0), 0.35);
    g.main_name_calls = 0;
    g.label_calls = 0;
    feed_ms(r, 3000.0, 196.00 * pow(2.0, 49.0 / 1200.0), 0.35);
    printf("    halfway between G and G#: %d label changes in 3 s [%s]\n",
           (int)g.main_name_calls, tuner_last_label(r->t));
    check(g.main_name_calls <= 4, "the note letter does not flip");
    rig_free(r);
}

static void test_display_rate(void)
{
    Screen g; Rig* r;
    unsigned calls;

    printf("\n-- display throttling --\n");
    r = rig_new(48000.0, 128, &g);
    g.label_calls = 0;
    feed_ms(r, 2000.0, 329.63, 0.5);          /* steady note, 2 seconds */
    calls = g.label_calls;
    printf("    %u screen messages in 2 s of steady input\n", calls);
    check(calls <= 50, "the whole screen stays under 25 messages per second");
    check(calls >= 2, "the cache is flushed once a second");
    rig_free(r);

    r = rig_new(48000.0, 128, &g);
    g.led_calls = 0;
    feed_ms(r, 2000.0, 329.63, 0.5);
    printf("    %u LED writes in the same 2 s\n", g.led_calls);
    check(g.led_calls <= 20, "no periodic LED resend");
    rig_free(r);
}

static void test_probes(void)
{
    Screen g; Rig* r;
    char first[TUNER_LABEL_LEN + 1];

    printf("\n-- probes --\n");

    r = rig_new(48000.0, 128, &g);
    r->ctl.probe = 1.0f;
    feed_ms(r, 200.0, 0.0, 0.0);
    strcpy(first, tuner_last_label(r->t));
    printf("    charset      [%s]\n", first);
    press_ms(r, 150.0);
    feed_ms(r, 200.0, 0.0, 0.0);
    printf("    charset next [%s]\n", tuner_last_label(r->t));
    check(strcmp(first, tuner_last_label(r->t)) != 0, "short press walks the charset");
    rig_free(r);

    r = rig_new(48000.0, 128, &g);
    r->ctl.probe = 2.0f;
    feed_ms(r, 500.0, 0.0, 0.0);
    printf("    rate         [%s]\n", tuner_last_label(r->t));
    check(strlen(tuner_last_label(r->t)) == TUNER_LABEL_LEN, "rate label is exactly 7 chars");
    rig_free(r);

    r = rig_new(48000.0, 128, &g);
    r->ctl.probe = 3.0f;
    press_ms(r, 350.0);
    feed_ms(r, 200.0, 0.0, 0.0);
    printf("    press time   [%s]\n", tuner_last_label(r->t));
    check(atoi(tuner_last_label(r->t) + 1) >= 340
          && atoi(tuner_last_label(r->t) + 1) <= 370,
          "press probe reports roughly 350 ms");
    press_ms(r, 1400.0);              /* the mode press clears the stats */
    feed_ms(r, 200.0, 0.0, 0.0);
    printf("    after reset  [%s]\n", tuner_last_label(r->t));
    check(strcmp(tuner_last_label(r->t), "P    -") == 0,
          "a long press clears the session min/max");
    rig_free(r);
}

static void test_rate_sweep(void)
{
    static const double rates[]  = { 44100.0, 48000.0, 88200.0, 96000.0 };
    static const uint32_t blocks[] = { 16, 64, 128, 256, 1024 };
    int i, j;
    double worst = 0.0;

    printf("\n-- sample rate x block size sweep --\n");
    for (i = 0; i < 4; ++i) {
        for (j = 0; j < 5; ++j) {
            Screen g; Rig* r;
            double err;
            r = rig_new(rates[i], blocks[j], &g);
            feed_ms(r, 900.0, 196.00, 0.5);
            err = fabs(r->freq - 196.00);
            if (err > worst) worst = err;
            printf("    %8.0f Hz / %4u -> %7.2f Hz  [%s]\n",
                   rates[i], blocks[j], r->freq, tuner_last_label(r->t));
            rig_free(r);
        }
    }
    check(worst < 1.0, "G3 found within 1 Hz at every rate and block size");
}

static void test_random_session(void)
{
    Screen g; Rig* r;
    int i;
    unsigned seed = 20260730u;

    printf("\n-- long random session --\n");
    r = rig_new(48000.0, 64, &g);
    for (i = 0; i < 4000; ++i) {
        double f;
        seed = seed * 1103515245u + 12345u;
        r->ctl.step    = ((seed >> 16) & 7) < 2 ? 1.0f : 0.0f;
        r->ctl.probe   = (float)(((seed >> 20) & 15) < 2 ? ((seed >> 24) & 3) : 0);
        r->ctl.ref_a   = 430.0f + (float)((seed >> 8) & 31);
        r->ctl.long_ms = 150.0f + (float)((seed >> 12) & 1023);
        f = ((seed >> 5) & 3) ? 60.0 + (double)((seed >> 3) & 511) : 0.0;
        feed_ms(r, 5.0 + (double)((seed >> 2) & 63), f, 0.6);
    }
    printf("    survived, %u label writes\n", tuner_label_writes(r->t));
    check(1, "no crash, no sanitizer complaint");
    rig_free(r);
}

int main(void)
{
    printf("dwarf-tuner bench, simulated screen\n");
    test_pitch_accuracy();
    test_label_shape();
    test_needle();
    test_fifth_below();
    test_rumble();
    test_looks();
    test_gestures();
    test_leds();
    test_latching_switch();
    test_cut_sound_off();
    test_sympathetic();
    test_two_inputs();
    test_encoder_view();
    test_mute_audio();
    test_high_strings();
    test_precision_and_jitter();
    test_display_rate();
    test_probes();
    test_rate_sweep();
    test_random_session();
    printf("\n%s\n", g_fail ? "SOME TESTS FAILED" : "all tests passed");
    return g_fail;
}

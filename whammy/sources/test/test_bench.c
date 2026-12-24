/*
 * Test bench for stage-whammy, runs on the computer with a SIMULATED
 * HMI screen (a bench without HMI never runs the display code, and that
 * is where the bugs hide - looper lesson).
 *
 *  T1  port table sanity (indices, symbols, defaults inside bounds)
 *  T2  bypass identity: no press => out == in, bit exact, at every
 *      sample rate x block size combination
 *  T3  press / release cycle, then identity must come back bit exact
 *  T4  screen rate: worst case fast ramps, messages/s must stay low
 *  T5  long random session hammering everything (run with sanitizers)
 *  T6  label content: 7 chars max, CAPS + '=' '-' only, no accents
 *  ... T7 to T15: one per rule added since (see each)
 *  T16 the second engine (Poly): silent at rest, a bend that comes back to the note
 *  T17 the three screen encoders: fields, times, octaves, the port put back in the middle
 *  T18 the drawn screen: a whole picture first, a byte budget kept, the page's name on its tab
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include <lv2/core/lv2.h>
#include "lv2-hmi.h"
#include "control-input-port-change-request.h"
#include "alabs-hmi-widgets.h"

extern const LV2_Descriptor* lv2_descriptor(uint32_t);

/* ----------------------------------------------------- simulated screen -- */

#define N_PORTS 44
typedef struct {
    char   label[N_PORTS][32];
    char   value[N_PORTS][32];
    float  indicator[N_PORTS];
    int    led[N_PORTS];
    long   msg_count;          /* every set_* call */
    long   bad_labels;
    double sr;
} SimScreen;

static SimScreen scr;

static int label_ok(const char* s)
{
    size_t n = strlen(s);
    if (n > 7) return 0;
    for (size_t i = 0; i < n; ++i) {
        char c = s[i];
        int ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
              || c == ' ' || c == '=' || c == '-';
        if (!ok) return 0;
    }
    return 1;
}

static void sim_led(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a,
                    LV2_HMI_LED_Colour c, int on, int off)
{ (void)h; (void)on; (void)off; scr.led[(int)(intptr_t)a] = (int)c; scr.msg_count++; }

static void sim_led_b(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a,
                      LV2_HMI_LED_Colour c, int br)
{ (void)h; (void)br; scr.led[(int)(intptr_t)a] = (int)c; scr.msg_count++; }

static void sim_label(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a,
                      const char* text)
{
    (void)h;
    int p = (int)(intptr_t)a;
    snprintf(scr.label[p], sizeof scr.label[p], "%s", text);
    if (!label_ok(text)) { scr.bad_labels++; fprintf(stderr, "BAD LABEL '%s'\n", text); }
    scr.msg_count++;
}

static void sim_value(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{
    (void)h;
    int p = (int)(intptr_t)a;
    snprintf(scr.value[p], sizeof scr.value[p], "%s", t);
    if (!label_ok(t)) { scr.bad_labels++; fprintf(stderr, "BAD VALUE '%s'\n", t); }
    scr.msg_count++;
}
static void sim_unit(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; (void)a; (void)t; scr.msg_count++; }
static void sim_ind(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, float v)
{
    (void)h;
    assert(v >= -0.001f && v <= 1.001f);
    scr.indicator[(int)(intptr_t)a] = v;
    scr.msg_count++;
}
static void sim_popup(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a,
                      LV2_HMI_Popup_Style s, const char* ti, const char* tx)
{ (void)h; (void)a; (void)s; (void)ti; (void)tx; scr.msg_count++; }

static LV2_HMI_WidgetControl widget = {
    .handle = NULL,
    .size = sizeof(LV2_HMI_WidgetControl),
    .set_led_with_blink = sim_led,
    .set_led_with_brightness = sim_led_b,
    .set_label = sim_label,
    .set_value = sim_value,
    .set_unit = sim_unit,
    .set_indicator = sim_ind,
    .popup_message = sim_popup,
};

/* -------------------------------------------------------------- harness -- */

/* the host's side of the two features build 15 added: a port the plugin asks to be set (the request is
   obeyed at once, as mod-host does between two blocks), and the picture it sends */
static float* req_ctrl;                      /* the rig's ports */
static long   req_count;
static int    req_last_port; static float req_last_value;
static LV2_ControlInputPort_Change_Status sim_request(LV2_ControlInputPort_Change_Request_Handle h, uint32_t port, float value)
{
    (void)h;
    if (port >= N_PORTS) return LV2_CONTROL_INPUT_PORT_CHANGE_ERR_INVALID_INDEX;
    req_ctrl[port] = value; req_count++; req_last_port = (int)port; req_last_value = value;
    return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS;
}
static LV2_ControlInputPort_Change_Request sim_req = { NULL, sim_request };

static uint8_t pic[64][128];                 /* what the device shows */
static long    pic_bytes, pic_sends;
static void sim_draw(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget wgt, uint16_t x, uint16_t y, uint16_t w, uint16_t hh, const uint8_t* bits)
{
    (void)h; (void)wgt;
    const int stride = (w + 7) / 8;
    assert(x + w <= 128 && y + hh <= 64 && "a band must stay inside the picture");
    for (int j = 0; j < hh; ++j) for (int i = 0; i < w; ++i) pic[y + j][x + i] = (bits[j * stride + i / 8] >> (7 - (i & 7))) & 1;
    pic_bytes += stride * hh; pic_sends++;
}
static ALABS_HMI_WidgetDraw sim_wd = { sizeof(ALABS_HMI_WidgetDraw), NULL, sim_draw };

typedef struct {
    LV2_Handle h;
    const LV2_Descriptor* d;
    const LV2_HMI_PluginNotification* notif;
    float ctrl[N_PORTS];
    float *in, *out;
    uint32_t bs;
} Rig;

static void rig_open(Rig* r, double sr, uint32_t bs, int with_hmi)
{
    memset(&scr, 0, sizeof scr);
    scr.sr = sr;
    r->d = lv2_descriptor(0);
    assert(r->d);
    LV2_Feature hf = { LV2_HMI__WidgetControl, &widget };
    LV2_Feature rf = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &sim_req };
    LV2_Feature df = { ALABS_HMI__WidgetDraw, &sim_wd };
    const LV2_Feature* feats[] = { &hf, &rf, &df, NULL };
    req_ctrl = r->ctrl; req_count = 0; pic_bytes = pic_sends = 0; memset(pic, 0, sizeof pic);
    r->h = r->d->instantiate(r->d, sr, ".", with_hmi ? feats : NULL);
    assert(r->h);
    r->bs = bs;
    r->in  = calloc(bs, sizeof(float));
    r->out = calloc(bs, sizeof(float));
    memset(r->ctrl, 0, sizeof r->ctrl);
    r->ctrl[6] = 0; r->ctrl[7] = 0.5f; r->ctrl[8] = 300; r->ctrl[9] = 300; r->ctrl[10] = 300;
    r->ctrl[19] = 300; r->ctrl[20] = 300;
    r->ctrl[23] = 0.5f; r->ctrl[24] = 1500; r->ctrl[25] = 1500;
    r->d->connect_port(r->h, 0, r->in);
    r->d->connect_port(r->h, 1, r->out);
    for (int p = 2; p < N_PORTS; ++p)
        r->d->connect_port(r->h, p, &r->ctrl[p]);
    r->notif = r->d->extension_data
             ? (const LV2_HMI_PluginNotification*)r->d->extension_data(LV2_HMI__PluginNotification)
             : NULL;
    if (with_hmi) {
        assert(r->notif);
        LV2_HMI_AddressingInfo info = { 0 };
        info.caps = LV2_HMI_AddressingCapability_LED | LV2_HMI_AddressingCapability_Label
                  | LV2_HMI_AddressingCapability_Value | LV2_HMI_AddressingCapability_Indicator;
        for (int p = 2; p < N_PORTS; ++p)
            r->notif->addressed(r->h, p, (LV2_HMI_Addressing)(intptr_t)p, &info);
    }
    r->d->activate(r->h);
}

static void rig_close(Rig* r)
{
    r->d->cleanup(r->h);
    free(r->in); free(r->out);
}

static uint32_t rng_state = 22222;
static uint32_t rng(void) { rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5; return rng_state; }
static float frand(void) { return (float)(rng() & 0xFFFFFF) / (float)0xFFFFFF; }

static void fill_noise(float* b, uint32_t n)
{ for (uint32_t i = 0; i < n; ++i) b[i] = frand() * 2.0f - 1.0f; }

/* ------------------------------------------------------------------ T1 -- */
static void t1_ports(void)
{
    /* the truth table lives in the TTL; here we check the code side by
       poking every port index and expecting no crash + neutral cell rule */
    Rig r; rig_open(&r, 48000, 128, 1);
    r.d->connect_port(r.h, 21, NULL);        /* unconnected -> neutral cell */
    fill_noise(r.in, r.bs);
    r.d->run(r.h, r.bs);
    rig_close(&r);
    printf("T1 ports/neutral-cell        OK\n");
}

/* ------------------------------------------------------------------ T2 -- */
static void t2_bypass_identity(void)
{
    const double srs[] = { 44100, 48000, 96000 };
    const uint32_t bss[] = { 16, 128, 1024 };
    for (int s = 0; s < 3; ++s) for (int b = 0; b < 3; ++b) {
        Rig r; rig_open(&r, srs[s], bss[b], 1);
        for (int blk = 0; blk < 500; ++blk) {
            fill_noise(r.in, r.bs);
            r.d->run(r.h, r.bs);
            if (memcmp(r.in, r.out, r.bs * sizeof(float)) != 0) {
                fprintf(stderr, "T2 FAIL sr=%g bs=%u blk=%d\n", srs[s], bss[b], blk);
                exit(1);
            }
        }
        rig_close(&r);
    }
    printf("T2 bypass identity           OK (3 sr x 3 bs, bit exact)\n");
}

/* ------------------------------------------------------------------ T3 -- */
static void t3_press_cycle(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[8] = 100; r.ctrl[9] = 100; r.ctrl[19] = 100; r.ctrl[20] = 100;

    /* press HIGH for 0.5 s */
    r.ctrl[2] = 1.0f;
    int engaged_differs = 0;
    for (int blk = 0; blk < 187; ++blk) {
        fill_noise(r.in, r.bs);
        r.d->run(r.h, r.bs);
        if (memcmp(r.in, r.out, r.bs * sizeof(float)) != 0) engaged_differs = 1;
    }
    assert(engaged_differs && "engine must actually process while pressed");
    float top = scr.indicator[7];
    assert(top > 0.95f && "indicator must reach the top on a held up-bend");

    /* release, wait 1 s, identity must come back bit exact */
    r.ctrl[2] = 0.0f;
    int back = -1;
    for (int blk = 0; blk < 375; ++blk) {
        fill_noise(r.in, r.bs);
        r.d->run(r.h, r.bs);
        if (back < 0 && memcmp(r.in, r.out, r.bs * sizeof(float)) == 0)
            back = blk;
    }
    assert(back >= 0 && "bypass identity must return after release");
    /* and stay */
    for (int blk = 0; blk < 100; ++blk) {
        fill_noise(r.in, r.bs);
        r.d->run(r.h, r.bs);
        assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0);
    }
    float mid = scr.indicator[7];
    assert(fabsf(mid - 0.5f) < 0.02f && "indicator must rest at mid (convention B)");

    /* down bend: indicator must go BELOW mid */
    r.ctrl[3] = 1.0f;
    for (int blk = 0; blk < 187; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(scr.indicator[7] < 0.05f && "down bend must empty the bar");
    r.ctrl[3] = 0.0f;
    for (int blk = 0; blk < 375; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }

    rig_close(&r);
    printf("T3 press/release cycle       OK (identity back, bar B ok)\n");
}

/* ------------------------------------------------------------------ T4 -- */
static void t4_screen_rate(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[8] = 0; r.ctrl[9] = 0; r.ctrl[10] = 0; r.ctrl[19] = 0; r.ctrl[20] = 0;
    long worst = 0;
    for (int sec = 0; sec < 10; ++sec) {
        long before = scr.msg_count;
        for (int blk = 0; blk < 375; ++blk) {
            if ((blk % 5) == 0) {          /* hammer: 75 press/release per s */
                static const int wham[7] = { 2, 3, 4, 14, 15, 16, 17 };
                int b = wham[rng() % 7];
                r.ctrl[b] = r.ctrl[b] > 0.5f ? 0.0f : 1.0f;
            }
            fill_noise(r.in, r.bs);
            r.d->run(r.h, r.bs);
        }
        long per_s = scr.msg_count - before;
        if (sec > 0 && per_s > worst) worst = per_s;   /* skip the initial page paint */
    }
    rig_close(&r);
    printf("T4 screen rate               OK (worst %ld msg/s", worst);
    if (worst > 60) { printf(" TOO HIGH)\n"); exit(1); }
    printf(", budget respected)\n");
}

/* ------------------------------------------------------------------ T5 -- */
static void t5_random_session(void)
{
    const double srs[] = { 44100, 48000, 96000 };
    for (int s = 0; s < 3; ++s) {
        Rig r; rig_open(&r, srs[s], 64 + (rng() % 512), 1);
        for (long blk = 0; blk < 40000; ++blk) {
            if ((rng() & 15) == 0) {
                int p = 2 + (rng() % 20);
                float lo = 0, hi = 1;
                if ((p >= 8 && p <= 10) || p >= 19) hi = 3000;
                if (p == 11) hi = 100;
                r.ctrl[p] = lo + frand() * (hi - lo);
                if ((p >= 2 && p <= 6) || (p >= 12 && p <= 18)) r.ctrl[p] = r.ctrl[p] > 0.5f ? 1.0f : 0.0f;
            }
            if ((rng() & 1023) == 0 && r.notif) {   /* pages come and go */
                int p = 2 + (rng() % 20);
                if (rng() & 1) r.notif->unaddressed(r.h, p);
                else {
                    LV2_HMI_AddressingInfo info = { 0 };
                    info.caps = 0x1F;
                    r.notif->addressed(r.h, p, (LV2_HMI_Addressing)(intptr_t)p, &info);
                }
            }
            fill_noise(r.in, r.bs);
            r.d->run(r.h, r.bs);
            for (uint32_t i = 0; i < r.bs; ++i) {
                assert(r.out[i] == r.out[i] && "NaN in output");
                assert(fabsf(r.out[i]) < 8.0f && "runaway output");
            }
        }
        rig_close(&r);
    }
    printf("T5 random session            OK (3 sr, 120k blocks, no NaN)\n");
}

/* ------------------------------------------------------------------ T6 -- */
static void t6_labels(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[2] = 1.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    r.ctrl[2] = 0.0f;
    /* cycle the target from foot and from encoder */
    for (int k = 0; k < 6; ++k) {
        r.ctrl[5] = r.ctrl[5] > 0.5f ? 0.0f : 1.0f;
        r.d->run(r.h, r.bs);
    }
    r.ctrl[6] = 1.0f;
    r.d->run(r.h, r.bs);
    rig_close(&r);
    assert(scr.bad_labels == 0);
    printf("T6 label charset/length      OK (7 chars, safe charset)\n");
}

/* ---------------------------------------------------------------- no HMI -- */
static void t7_no_hmi(void)
{
    Rig r; rig_open(&r, 48000, 128, 0);   /* host without WidgetControl */
    r.ctrl[2] = 1.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    r.ctrl[2] = 0.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    rig_close(&r);
    printf("T7 host without HMI          OK\n");
}


/* ------------------------------------------------------------------ T8 -- */
/* label bar direction: highs fill from empty, lows empty from full */
static void t8_bar_direction(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[8] = 2000; r.ctrl[9] = 2000; r.ctrl[19] = 2000; r.ctrl[20] = 2000;

    /* highs: first bar seen must be near empty, last near full */
    r.ctrl[2] = 1.0f;
    char first[32] = "", last[32] = "";
    for (int blk = 0; blk < 900; ++blk) {
        fill_noise(r.in, r.bs); r.d->run(r.h, r.bs);
        const char* L = scr.label[2];
        if (L[0] == '-' || L[0] == '=') {
            if (!first[0]) snprintf(first, sizeof first, "%s", L);
            snprintf(last, sizeof last, "%s", L);
        }
    }
    fflush(stdout); printf("   highs: first '%s' last '%s'\n", first, last); fflush(stdout);
    assert(first[0] == '-' && "highs bar must start empty");
    assert(last[0] == '=' && last[6] == '=' && "highs bar must end full");
    r.ctrl[2] = 0.0f;
    for (int blk = 0; blk < 1200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }

    /* lows: first bar near full, last near empty */
    r.ctrl[3] = 1.0f;
    first[0] = last[0] = '\0';
    for (int blk = 0; blk < 900; ++blk) {
        fill_noise(r.in, r.bs); r.d->run(r.h, r.bs);
        const char* L = scr.label[3];
        if (L[0] == '-' || L[0] == '=') {
            if (!first[0]) snprintf(first, sizeof first, "%s", L);
            snprintf(last, sizeof last, "%s", L);
        }
    }
    fflush(stdout); printf("   lows : first '%s' last '%s'\n", first, last); fflush(stdout);
    assert(first[0] == '=' && first[6] == '=' && "lows bar must start full");
    assert(last[6] == '-' && "lows bar must end empty");
    r.ctrl[3] = 0.0f;
    for (int blk = 0; blk < 1200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }

    rig_close(&r);
    printf("T8 label bar direction       OK\n");
}


/* ------------------------------------------------------------------ T9 -- */
/* global TIME knob sets both sides; last manipulated control wins */
static long fall_blocks(Rig* r)
{
    r->ctrl[2] = 1.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r->in, r->bs); r->d->run(r->h, r->bs); }
    r->ctrl[2] = 0.0f;
    long back = -1;
    for (int blk = 0; blk < 2000; ++blk) {
        fill_noise(r->in, r->bs); r->d->run(r->h, r->bs);
        if (memcmp(r->in, r->out, r->bs * sizeof(float)) == 0) { back = blk; break; }
    }
    assert(back >= 0);
    return back;
}

static void t9_time_both(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    /* one pass first: at load the specific Rise/Fall ports win, a TIME
       move only counts once the plugin has seen the baseline */
    r.d->run(r.h, r.bs);
    /* rise/fall at defaults (300); move TIME -> both become 1000 */
    r.ctrl[10] = 1000.0f;
    long slow = fall_blocks(&r);
    /* now move FALL -> it wins over TIME for its side */
    r.ctrl[9] = 100.0f;
    long fast = fall_blocks(&r);
    /* and TIME again -> takes both back */
    r.ctrl[10] = 999.0f;
    long slow2 = fall_blocks(&r);
    fflush(stdout); printf("   fall: time=1000 -> %ld blk, fall=100 -> %ld blk, time=999 -> %ld blk\n",
           slow, fast, slow2); fflush(stdout);
    assert(slow > 300 && "TIME must slow the fall");        /* ~375 blk at 1 s */
    assert(fast < 100 && "FALL must win after being moved"); /* ~37 blk at .1 s */
    assert(slow2 > 300 && "TIME must win again");
    rig_close(&r);
    printf("T9 time both / last wins     OK\n");
}


/* ----------------------------------------------------------------- T10 -- */
/* direct selectors arm without bending; STEP TGT still toggles */
static void t10_selectors(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.d->run(r.h, r.bs);
    /* arm Low by SEL LO: no bend must start */
    r.ctrl[13] = 1.0f;
    for (int blk = 0; blk < 500; ++blk) {
        fill_noise(r.in, r.bs); r.d->run(r.h, r.bs);
        assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0
               && "arming must not bend");
    }
    assert(strcmp(scr.value[5], "LOW") == 0 && "TARGET value must show LOW");
    assert(strcmp(scr.value[13], "ARMED") == 0 && "SEL LO must show ARMED");
    /* UNI must now bend DOWN */
    r.ctrl[4] = 1.0f;
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(scr.indicator[7] < 0.05f && "UNI must follow the armed Low");
    r.ctrl[4] = 0.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    /* arm High by SEL HI, momentary style: two changes, same meaning */
    r.ctrl[12] = 1.0f; r.d->run(r.h, r.bs);
    r.ctrl[12] = 0.0f; r.d->run(r.h, r.bs);
    for (int blk = 0; blk < 500; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(strcmp(scr.value[5], "HIGH") == 0 && "TARGET value must show HIGH");
    r.ctrl[4] = 1.0f;
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(scr.indicator[7] > 0.95f && "UNI must follow the armed High");
    r.ctrl[4] = 0.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    /* STEP TGT still flips */
    r.ctrl[5] = 1.0f;
    for (int blk = 0; blk < 500; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(strcmp(scr.value[5], "LOW") == 0 && "STEP TGT must still toggle");
    rig_close(&r);
    printf("T10 selectors                OK\n");
}


/* ----------------------------------------------------------------- T11 -- */
/* the duplicate buttons are the SAME bend: each triplet member must
   behave exactly like its leader, and a second press must not disturb
   a bend already running */
static void t11_duplicates(void)
{
    static const int hi[3] = { 2, 14, 15 };
    static const int lo[3] = { 3, 16, 17 };

    for (int k = 0; k < 3; ++k) {
        Rig r; rig_open(&r, 48000, 128, 1);
        r.ctrl[8] = 100; r.ctrl[9] = 100; r.ctrl[19] = 100; r.ctrl[20] = 100;

        r.ctrl[hi[k]] = 1.0f;
        for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
        assert(scr.indicator[7] > 0.95f && "every HIGH twin must bend up");
        r.ctrl[hi[k]] = 0.0f;
        for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
        assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0 && "identity back");

        r.ctrl[lo[k]] = 1.0f;
        for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
        assert(scr.indicator[7] < 0.05f && "every LOW twin must bend down");
        r.ctrl[lo[k]] = 0.0f;
        for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
        rig_close(&r);
    }

    /* BUILD8 rule: the LAST press takes the engine, and only a press
       edge ever engages. That is what makes a dropped release harmless
       (see T13); the price is that releasing the newcomer does not fall
       back to a button still physically held. */
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[8] = 100; r.ctrl[9] = 100; r.ctrl[19] = 100; r.ctrl[20] = 100;
    r.ctrl[2] = 1.0f;                        /* HIGH held */
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(scr.indicator[7] > 0.95f);
    r.ctrl[16] = 1.0f;                       /* a LOW twin pressed on top */
    for (int blk = 0; blk < 300; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(scr.indicator[7] < 0.05f && "the newcomer takes the engine");
    r.ctrl[16] = 0.0f;                       /* release the newcomer */
    for (int blk = 0; blk < 600; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0
           && "no re-engage without a fresh press");
    r.ctrl[2] = 0.0f;
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    rig_close(&r);
    printf("T11 duplicate buttons        OK (3 twins each way, last press wins)\n");
}


/* ----------------------------------------------------------------- T12 -- */
/* RANGE: 2 octaves must actually double the travel, and the ramp time
   must still describe the WHOLE travel (a 2 oct bend at 300 ms takes
   300 ms, not 600) */
static long rise_blocks(Rig* r, int range2)
{
    r->ctrl[18] = range2 ? 1.0f : 0.0f;
    r->d->run(r->h, r->bs);
    r->ctrl[2] = 1.0f;
    long at_top = -1;
    for (int blk = 0; blk < 2000; ++blk) {
        fill_noise(r->in, r->bs); r->d->run(r->h, r->bs);
        if (at_top < 0 && scr.indicator[7] > 0.98f) at_top = blk;
    }
    assert(at_top >= 0 && "the bend must reach the top");
    r->ctrl[2] = 0.0f;
    for (int blk = 0; blk < 800; ++blk) { fill_noise(r->in, r->bs); r->d->run(r->h, r->bs); }
    return at_top;
}

static void t12_range(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[8] = 500; r.ctrl[9] = 500;
    long one = rise_blocks(&r, 0);
    long two = rise_blocks(&r, 1);
    printf("   montee au sommet: 1 oct %ld blk, 2 oct %ld blk\n", one, two);
    /* same wall clock either way: the ramp spans the whole travel */
    assert(two < one * 2 && "2 oct must not take twice as long");
    rig_close(&r);
    printf("T12 range 1/2 octaves        OK\n");
}


/* ----------------------------------------------------------------- T13 -- */
/* A dropped release must not hold the engine hostage. Reported from the
   stage: the low bend stuck on and the LED stayed blue whatever was
   pressed afterwards. */
static void t13_lost_release(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[8] = 50; r.ctrl[9] = 50; r.ctrl[19] = 50; r.ctrl[20] = 50;

    r.ctrl[3] = 1.0f;                       /* LOW pressed... */
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    /* ...and its release is LOST: the port stays at 1 for ever */

    r.ctrl[2] = 1.0f;
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(scr.indicator[7] > 0.95f && "a fresh press must take the engine");
    r.ctrl[2] = 0.0f;
    for (int blk = 0; blk < 600; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0
           && "the stale port must NOT re-grab the engine");

    /* and the stale port heals on its own next release */
    r.ctrl[3] = 0.0f; r.d->run(r.h, r.bs);
    r.ctrl[3] = 1.0f;
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(scr.indicator[7] < 0.05f && "the low button works again");
    r.ctrl[3] = 0.0f;
    for (int blk = 0; blk < 600; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0);
    rig_close(&r);
    printf("T13 lost release recovery    OK\n");
}

/* ----------------------------------------------------------------- T14 -- */
static void t14_times_per_direction(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.d->run(r.h, r.bs);
    r.ctrl[8] = 100; r.ctrl[9] = 100;
    r.ctrl[19] = 1500; r.ctrl[20] = 1500;

    r.ctrl[2] = 1.0f;
    long thi = -1;
    for (int blk = 0; blk < 1200; ++blk) {
        fill_noise(r.in, r.bs); r.d->run(r.h, r.bs);
        if (thi < 0 && scr.indicator[7] > 0.98f) thi = blk;
    }
    r.ctrl[2] = 0.0f;
    for (int blk = 0; blk < 1200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }

    r.ctrl[3] = 1.0f;
    long tlo = -1;
    for (int blk = 0; blk < 1200; ++blk) {
        fill_noise(r.in, r.bs); r.d->run(r.h, r.bs);
        if (tlo < 0 && scr.indicator[7] < 0.02f) tlo = blk;
    }
    r.ctrl[3] = 0.0f;
    for (int blk = 0; blk < 1200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    printf("   sommet atteint: haut %ld blk, bas %ld blk\n", thi, tlo);
    assert(thi > 0 && tlo > 0);
    assert(tlo > thi * 4 && "the low side must follow its own, slower time");

    r.ctrl[10] = 100.0f;
    r.ctrl[3] = 1.0f;
    long tlo2 = -1;
    for (int blk = 0; blk < 1200; ++blk) {
        fill_noise(r.in, r.bs); r.d->run(r.h, r.bs);
        if (tlo2 < 0 && scr.indicator[7] < 0.02f) tlo2 = blk;
    }
    r.ctrl[3] = 0.0f;
    for (int blk = 0; blk < 600; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(tlo2 > 0 && tlo2 < thi * 3 && "TIME BOTH must override the low pair");
    rig_close(&r);
    printf("T14 times per direction      OK\n");
}


/* ----------------------------------------------------------------- T15 -- */
/* the low side now has its OWN octave range, and the position output
   must follow the bend for the web meter */
static void t15_range_low_and_position(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.d->run(r.h, r.bs);
    r.ctrl[8] = 60; r.ctrl[9] = 60; r.ctrl[19] = 60; r.ctrl[20] = 60;
    r.ctrl[18] = 0.0f;    /* high: 1 oct */
    r.ctrl[21] = 1.0f;    /* low : 2 oct */

    /* position must rest at 0 */
    for (int blk = 0; blk < 40; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(fabsf(r.ctrl[22]) < 0.01f && "position must rest at zero");

    /* HIGH: position reaches +1 and the pitch is one octave */
    r.ctrl[2] = 1.0f;
    for (int blk = 0; blk < 200; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(r.ctrl[22] > 0.98f && "position must reach +1 on a high bend");
    r.ctrl[2] = 0.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(fabsf(r.ctrl[22]) < 0.01f);

    /* LOW: position reaches -1 */
    r.ctrl[3] = 1.0f;
    for (int blk = 0; blk < 300; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(r.ctrl[22] < -0.98f && "position must reach -1 on a low bend");
    r.ctrl[3] = 0.0f;
    for (int blk = 0; blk < 500; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0);

    /* an unconnected output must not crash, and must not be written to
       the shared read-only neutral cell */
    r.d->connect_port(r.h, 22, NULL);
    r.ctrl[3] = 1.0f;
    for (int blk = 0; blk < 100; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    r.ctrl[3] = 0.0f;
    for (int blk = 0; blk < 400; ++blk) { fill_noise(r.in, r.bs); r.d->run(r.h, r.bs); }
    rig_close(&r);
    printf("T15 low range + position     OK\n");
}

/* ----------------------------------------------------------------- T16 -- */
/* the second engine: out == in at rest whatever the engine, a bend that sounds, and the note back after it */
static void t16_poly(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    r.ctrl[43] = 1.0f; r.ctrl[8] = 60; r.ctrl[9] = 60;
    double ph = 0.0, differs = 0.0;
    for (int blk = 0; blk < 1400; ++blk) {
        for (uint32_t i = 0; i < r.bs; ++i) { r.in[i] = 0.4f * (float)sin(ph); ph += 2.0 * M_PI * 196.0 / 48000.0; }
        r.ctrl[2] = (blk >= 200 && blk < 700) ? 1.0f : 0.0f;
        r.d->run(r.h, r.bs);
        for (uint32_t i = 0; i < r.bs; ++i) assert(r.out[i] == r.out[i] && fabsf(r.out[i]) < 2.0f && "Poly must stay finite and bounded");
        if (blk < 200 || blk >= 1100) assert(memcmp(r.in, r.out, r.bs * sizeof(float)) == 0 && "Poly: out == in when no bend is on");
        if (blk >= 400 && blk < 700) for (uint32_t i = 0; i < r.bs; ++i) differs += fabs((double)r.out[i] - (double)r.in[i]);
    }
    assert(differs > 100.0 && "Poly: a held bend must not be the dry note");
    rig_close(&r);
    printf("T16 second engine (Poly)     OK (identity at rest, bend, identity back)\n");
}

/* ----------------------------------------------------------------- T17 -- */
static void blocks(Rig* r, int n) { for (int b = 0; b < n; ++b) { fill_noise(r->in, r->bs); r->d->run(r->h, r->bs); } }
/* one notch: the port leaves its middle, the plugin reads the turn and asks for the middle back */
static void notch(Rig* r, int port, float off) { r->ctrl[port] += off; blocks(r, 4); }

static void t17_screen_encoders(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    blocks(&r, 500);
    assert(strcmp(scr.value[5], "HIGH") == 0);
    /* encoder 1, one notch left: from the UP times to the DOWN times - the side follows */
    notch(&r, 23, -0.005f);
    assert(fabsf(r.ctrl[23] - 0.5f) < 1e-6f && "the encoder must be put back in the middle");
    blocks(&r, 500);
    assert(strcmp(scr.value[5], "LOW") == 0 && "walking to a DOWN field arms Low");
    /* encoder 2 on the DOWN times: the low go time, 10 ms a notch from 300 */
    notch(&r, 24, +15.0f);
    assert(fabsf(r.ctrl[19] - 310.0f) < 1e-3f && "one notch up from 300 ms is 310 ms");
    assert(fabsf(r.ctrl[24] - 1500.0f) < 1e-3f);
    notch(&r, 24, -15.0f); notch(&r, 24, -15.0f);
    assert(fabsf(r.ctrl[19] - 295.0f) < 1e-3f && "under 300 ms the notch is 5 ms");
    /* encoder 3: the low back time; the high times are left alone */
    notch(&r, 25, +15.0f);
    assert(fabsf(r.ctrl[20] - 310.0f) < 1e-3f && r.ctrl[8] == 300.0f && r.ctrl[9] == 300.0f);
    /* the middle coming back is not a turn: nothing more is asked while nothing is turned */
    { const long before = req_count; blocks(&r, 200); assert(req_count == before && "an echo must not be read as a gesture"); }
    /* one more notch left: the DOWN octave; encoder 2 flips it, encoder 3 does nothing there */
    notch(&r, 23, -0.005f);
    notch(&r, 24, +15.0f);
    assert(r.ctrl[21] == 1.0f && "encoder 2 on the DOWN octave field asks for two octaves");
    notch(&r, 24, -15.0f);
    assert(r.ctrl[21] == 0.0f && "and for one again, whichever way it is turned");
    { const float a = r.ctrl[19], b = r.ctrl[20]; notch(&r, 25, +15.0f); assert(r.ctrl[19] == a && r.ctrl[20] == b); }
    /* the far left is the end: more notches stay there; five to the right reach the UP octave */
    notch(&r, 23, -0.005f); notch(&r, 23, +0.005f); notch(&r, 23, +0.005f); notch(&r, 23, +0.005f); notch(&r, 23, +0.005f);
    blocks(&r, 500);
    assert(strcmp(scr.value[5], "HIGH") == 0 && "walking to an UP field arms High");
    notch(&r, 24, +15.0f);
    assert(r.ctrl[18] == 1.0f && "encoder 2 on the UP octave field asks for two octaves");
    /* a time never leaves 0 .. 3000 */
    notch(&r, 23, -0.005f);
    for (int k = 0; k < 400; ++k) notch(&r, 24, +15.0f);
    assert(r.ctrl[8] == 3000.0f);
    for (int k = 0; k < 600; ++k) notch(&r, 25, -15.0f);
    assert(r.ctrl[9] == 0.0f);
    rig_close(&r);
    printf("T17 screen encoders          OK (fields, times, octaves, middle put back)\n");
}

/* ----------------------------------------------------------------- T18 -- */
static int lit_rows(int y0, int y1) { int n = 0; for (int y = y0; y < y1; ++y) for (int x = 0; x < 128; ++x) n += pic[y][x]; return n; }

static void t18_drawn_screen(void)
{
    Rig r; rig_open(&r, 48000, 128, 1);
    const ALABS_HMI_WidgetNotification* wn = (const ALABS_HMI_WidgetNotification*)r.d->extension_data(ALABS_HMI__WidgetNotification);
    assert(wn && "the plugin must answer the widget notification");
    blocks(&r, 50);
    assert(pic_sends == 0 && "nothing is drawn before the screen is shown");
    ALABS_HMI_WidgetArea area; memset(&area, 0, sizeof area);
    area.size = sizeof area; area.width = 128; area.height = 64; area.pixelFormat = ALABS_HMI_PixelFormat_Mono1;
    wn->widget_shown(r.h, "other", (ALABS_HMI_Widget)(intptr_t)7, &area);
    blocks(&r, 50);
    assert(pic_sends == 0 && "another widget's name is not ours");
    wn->widget_shown(r.h, "whammy", (ALABS_HMI_Widget)(intptr_t)7, &area);
    blocks(&r, 2);
    assert(pic_sends == 8 && pic_bytes == 1024 && "the first picture goes whole: eight bands of 128 x 8");
    { int rule = 0; for (int x = 0; x < 128; ++x) rule += pic[9][x] + pic[52][x]; assert(rule == 256 && "the two rules of the frame"); }
    /* the worst case: a fast bend up and down for ten seconds, a few encoder notches - the bytes sent stay in budget */
    r.ctrl[8] = 40; r.ctrl[9] = 40;
    pic_bytes = 0;
    for (int blk = 0; blk < 3750; ++blk) {
        r.ctrl[2] = (blk / 30) & 1 ? 1.0f : 0.0f;
        if (blk % 100 == 50) r.ctrl[24] += (blk / 100) & 1 ? 15.0f : -15.0f;
        fill_noise(r.in, r.bs); r.d->run(r.h, r.bs);
    }
    assert(pic_bytes <= 10 * 6000 + 1100 && "the picture must keep its byte budget");
    r.ctrl[2] = 0.0f; blocks(&r, 600);
    /* the page's name: a tab over the top for a second, then the top as it was */
    { uint8_t top[12][128]; memcpy(top, pic, sizeof top);
      const char* nm = "SOLO"; for (int i = 0; i < 16; ++i) r.ctrl[27 + i] = i < 4 ? (float)nm[i] : 0.0f;
      r.ctrl[26] = 1.0f; blocks(&r, 40);
      assert(memcmp(top, pic, sizeof top) != 0 && "the page's name must come up");
      blocks(&r, 500);
      assert(memcmp(top, pic, sizeof top) == 0 && "and leave the top as it was"); }
    /* a held bend lights its foot and fills the gauge */
    { const int before = lit_rows(53, 64), gauge = lit_rows(14, 31);
      r.ctrl[2] = 1.0f; blocks(&r, 400);
      assert(lit_rows(53, 64) > before + 300 && "the foot bending is lit");
      assert(lit_rows(14, 31) > gauge + 100 && "the gauge fills with the bend");
      r.ctrl[2] = 0.0f; blocks(&r, 600); }
    /* hidden: nothing more is sent */
    wn->widget_hidden(r.h, (ALABS_HMI_Widget)(intptr_t)7);
    { const long before = pic_sends; r.ctrl[2] = 1.0f; blocks(&r, 300); assert(pic_sends == before && "a hidden screen gets nothing"); }
    rig_close(&r);
    printf("T18 drawn screen             OK (whole first, budget kept, name tab, foot and gauge)\n");
}

int main(void)
{
    t1_ports();
    t2_bypass_identity();
    t3_press_cycle();
    t4_screen_rate();
    t5_random_session();
    t6_labels();
    t7_no_hmi();
    t8_bar_direction();
    t9_time_both();
    t10_selectors();
    t11_duplicates();
    t12_range();
    t13_lost_release();
    t14_times_per_direction();
    t15_range_low_and_position();
    t16_poly();
    t17_screen_encoders();
    t18_drawn_screen();
    printf("ALL TESTS PASSED\n");
    return 0;
}

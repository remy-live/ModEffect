/* test_antilarsen.c — Anti-Larsen on this machine, under the sanitizers: the plugin whole (its functions
   are static), a host that grants port changes, a screen that receives the bands — and a room.

   The room is what makes a howl: what the plugin sends out comes back into its input after a delay,
   through a resonance, louder than it left (loop gain above 1), with an amplifier that clips softly so
   that a howl left alone settles instead of growing for ever. The same room is run once without the
   plugin (it must howl) and once with it (it must not).
   With AL_SHOTS=dir the pictures of the last test are left there as .pbm. */
#include "../src/antilarsen.c"
#include "check.h"
#include <math.h>

#define BLOCK 128
static AntiLarsen* a;
static float port[N_PORTS];
static float in[2][BLOCK], out[2][BLOCK];
static int bands, touched;                       /* touched: blocks where a lane with no cut came out different */
static uint32_t lcg = 12345;
static float noise(void) { lcg = lcg * 1664525u + 1013904223u; return (float)((int32_t)lcg) / 2147483648.f; }

static LV2_ControlInputPort_Change_Status host_sets(LV2_ControlInputPort_Change_Request_Handle h, uint32_t index, float value)
{
    (void)h; port[index] = value; return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS;
}
static void host_draws(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y, uint16_t wd, uint16_t ht, const uint8_t* bits)
{
    (void)h; (void)w; (void)bits; ++bands;
    CHECK(x % 8 == 0 && y % 8 == 0 && x + wd <= 128 && y + ht <= 64 && ht <= 8);
}
static void rig(int sens)
{
    static LV2_ControlInputPort_Change_Request ask = { NULL, host_sets };
    static ALABS_HMI_WidgetDraw draw;
    static const LV2_Feature f_ask = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &ask };
    static const LV2_Feature f_draw = { ALABS_HMI__WidgetDraw, &draw };
    static const LV2_Feature* const features[] = { &f_ask, &f_draw, NULL };
    draw.size = sizeof draw; draw.handle = NULL; draw.draw_bitmap = host_draws;
    if (a) cleanup(a);
    a = (AntiLarsen*)instantiate(NULL, 48000.0, NULL, features);
    memset(port, 0, sizeof port);
    port[P_ENC1] = port[P_ENC2] = port[P_ENC3] = 0.5f; port[P_SENS] = (float)sens; port[P_DEPTH] = 18.f;
    for (int i = 0; i < N_PORTS; ++i) connect_port(a, (uint32_t)i, &port[i]);
    for (int c = 0; c < 2; ++c) { connect_port(a, (uint32_t)(P_IN1 + 2 * c), in[c]); connect_port(a, (uint32_t)(P_OUT1 + 2 * c), out[c]); }
    memset(in, 0, sizeof in); bands = 0;
}
static int cuts(int lane) { int n = 0; for (int i = 0; i < N_NOTCH; ++i) n += a->lane[lane].notch[i].on; return n; }
static void block(void)
{
    const int c0 = cuts(0), c1 = cuts(1);
    run(a, BLOCK);
    if (!c0 && !cuts(0) && memcmp(in[0], out[0], sizeof in[0])) ++touched;
    if (!c1 && !cuts(1) && memcmp(in[1], out[1], sizeof in[1])) ++touched;
}

/* ------------------------------------------------------------ a room --- */
#define DELAY 480                                  /* 10 ms from the speaker back to the microphone */
static float dl[4096]; static int dp; static double rz1, rz2, rb0, rb2, ra1, ra2;
static void room(double hz, double q)
{
    const double w = 2 * M_PI * hz / 48000, al = sin(w) / (2 * q), a0 = 1 + al;
    rb0 = al / a0; rb2 = -al / a0; ra1 = -2 * cos(w) / a0; ra2 = (1 - al) / a0; rz1 = rz2 = 0; memset(dl, 0, sizeof dl);
}
/* lane 1 in the room for secs, with or without the plugin; the level of the last half second, dB */
static double in_the_room(double gain, double secs, int with)
{
    double e = 0; int n = 0;
    for (int blk = (int)(secs * 48000 / BLOCK); blk > 0; --blk) {
        for (int i = 0; i < BLOCK; ++i) {
            const double x = dl[(dp + i - DELAY) & 4095], y = rb0 * x + rz1;
            rz1 = -ra1 * y + rz2; rz2 = rb2 * x - ra2 * y;
            in[0][i] = 0.001f * noise() + (float)(gain * y);
        }
        if (with) block(); else memcpy(out[0], in[0], sizeof in[0]);
        for (int i = 0; i < BLOCK; ++i) { dl[dp & 4095] = (float)tanh(out[0][i]); dp = (dp + 1) & 4095; }
        if (blk < (int)(0.5 * 48000 / BLOCK)) for (int i = 0; i < BLOCK; ++i) { e += out[0][i] * out[0][i]; ++n; }
    }
    return 10 * log10(e / n + 1e-20);
}

/* ------------------------------------------------ things that are played --- */
static double now_s;
static void play(double secs, float (*src)(int lane, double t))
{
    for (int blk = (int)(secs * 48000 / BLOCK); blk > 0; --blk) {
        for (int i = 0; i < BLOCK; ++i) { in[0][i] = src ? src(0, now_s) : 0.f; in[1][i] = src ? src(1, now_s) : 0.f; now_s += 1.0 / 48000; }
        block();
    }
}
static float plucked(int lane, double t)      /* a note every 0.4 s, six harmonics, dying away; lane 2 an octave up, slower */
{
    static const double NOTE[8] = { 82.4, 110, 146.8, 196, 246.9, 329.6, 220, 164.8 };
    const double per = lane ? 0.9 : 0.4, tn = fmod(t, per), f = NOTE[(int)(t / per) % 8] * (lane ? 2 : 1);
    double v = 0; for (int h = 1; h <= 6; ++h) v += sin(2 * M_PI * f * h * tn) / h * exp(-tn * (1.5 + 0.8 * h));
    return (float)(0.3 * v);
}
static float sung(int lane, double t)         /* a held vowel, harmonics 6 dB apart; lane 1 with vibrato, lane 2 dead flat */
{
    const double f = lane ? 330 : 220, vib = lane ? 0 : 0.4 * sin(2 * M_PI * 5.5 * t);
    double v = 0; for (int h = 1; h <= 8; ++h) v += sin(2 * M_PI * f * h * t + h * vib) * pow(0.5, h - 1);
    return (float)(0.15 * v);
}
static float hiss(int lane, double t) { (void)t; return (lane ? 0.3f : 0.03f) * noise(); }
static double tone_hz[2];
static float tone(int lane, double t) { return tone_hz[lane] > 0 ? (float)(0.1 * sin(2 * M_PI * tone_hz[lane] * t)) : 0.f; }

static void turn(int p, int notches)
{
    for (int k = notches < 0 ? -notches : notches; k > 0; --k) { port[p] += notches > 0 ? 0.005f : -0.005f; play(0.09, NULL); }
    play(0.2, NULL);
}
static int lit(int x, int y) { return (a->scr.cur[y * RU_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1; }
static int count(int x, int y, int w, int h) { int n = 0; for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) n += lit(i, j); return n; }
static void show(void) { static const ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), 128, 64, ALABS_HMI_PixelFormat_Mono1 }; widget_shown(a, SP_SYMBOL, (ALABS_HMI_Widget)1, &area); }
static void shot(const char* name)
{
    const char* dir = getenv("AL_SHOTS"); char file[256]; FILE* fp;
    if (!dir) return;
    snprintf(file, sizeof file, "%s/%s.pbm", dir, name);
    fp = fopen(file, "wb"); if (!fp) return;
    fprintf(fp, "P4\n128 64\n"); fwrite(a->scr.cur, 1, RU_BYTES, fp); fclose(fp);
}

/* ---------------------------------------------------------------- tests --- */

static void a_howl_is_caught(void)
{
    static const struct { double hz, gain; } ROOM[] = { { 180, 1.26 }, { 1000, 1.06 }, { 1000, 1.6 }, { 3150, 1.26 }, { 180, 2.5 } };
    for (unsigned r = 0; r < sizeof ROOM / sizeof ROOM[0]; ++r)
        for (int sens = 1; sens <= 5; sens += 2) {
            const double secs = ROOM[r].gain > 2 ? 12 : 6;                           /* the wildest room takes longer to die down */
            double alone, held;
            room(ROOM[r].hz, 4); alone = in_the_room(ROOM[r].gain, secs, 0);
            rig(sens); room(ROOM[r].hz, 4); held = in_the_room(ROOM[r].gain, secs, 1);
            CHECK(alone > -12.0);                                               /* left alone, this room howls */
            if (!(held < -50.0)) { printf("room %.0f Hz gain %.2f sens %d: alone %.1f, held %.1f, cuts", ROOM[r].hz, ROOM[r].gain, sens, alone, held); for (int i = 0; i < N_NOTCH; ++i) if (a->lane[0].notch[i].on) printf(" %.0f/-%.0f/w%d", a->lane[0].notch[i].hz, a->lane[0].notch[i].depth, a->lane[0].notch[i].wide); printf("\n"); }
            CHECK(held < -50.0);                                                /* with the plugin it is back to its hiss */
            CHECK(cuts(0) >= 1 && cuts(1) == 0);
            { int near = 0;                                                     /* and a cut sits on the resonance (a tooth of the comb, 100 Hz apart) */
              for (int i = 0; i < N_NOTCH; ++i) if (a->lane[0].notch[i].on && fabs(a->lane[0].notch[i].hz - ROOM[r].hz) < 110.0) near = 1;
              CHECK(near); }
            CHECK(port[P_COUNT] == (float)cuts(0) && port[P_LAST] > 60.f);
        }
}

static void music_is_left_alone(void)
{
    static float (*const WHAT[3])(int, double) = { plucked, sung, hiss };
    for (int w = 0; w < 3; ++w)
        for (int sens = 1; sens <= 5; ++sens) { rig(sens); play(20, WHAT[w]); CHECK(cuts(0) == 0 && cuts(1) == 0); }
    CHECK(touched == 0);                                                        /* and with no cut in place, not a sample was changed */
}

static void a_bare_steady_sine_is_cut_too(void)    /* the stated limit: a whistle is a howl to this method */
{
    static const double HZ[5] = { 110, 440, 1000, 2500, 6000 };
    for (int k = 0; k < 5; ++k) {
        double e = 0; int n = 0;
        rig(3); tone_hz[0] = HZ[k]; tone_hz[1] = 0; play(4, tone);
        CHECK(cuts(0) == 1 && cuts(1) == 0);
        CHECK(fabs(a->lane[0].notch[0].hz - HZ[k]) < 1.5);                      /* found to the hertz */
        CHECK(a->lane[0].notch[0].depth == 18.f);                               /* deepened as far as DEPTH allows */
        for (int b = 0; b < 100; ++b) { for (int i = 0; i < BLOCK; ++i) { in[0][i] = tone(0, now_s); now_s += 1.0 / 48000; } block(); for (int i = 0; i < BLOCK; ++i) { e += out[0][i] * out[0][i]; ++n; } }
        CHECK(10 * log10(e / n) < -23.0 - 17.0);                                /* the sine (-23 dB RMS) comes out at least 17 dB lower */
    }
    rig(3); tone_hz[0] = 440; tone_hz[1] = 0; play(4, tone);                      /* the cut is narrow: an octave away nothing is lost */
    { double e = 0; int n = 0; tone_hz[0] = 880; play(1, tone);
      for (int b = 0; b < 100; ++b) { for (int i = 0; i < BLOCK; ++i) { in[0][i] = tone(0, now_s); now_s += 1.0 / 48000; } run(a, BLOCK); for (int i = 0; i < BLOCK; ++i) { e += out[0][i] * out[0][i]; ++n; } }
      CHECK(fabs(10 * log10(e / n) + 23.0) < 0.2 || cuts(0) == 2); }
}

static void the_settings(void)
{
    rig(0); tone_hz[0] = 1000; tone_hz[1] = 0; play(4, tone);
    CHECK(cuts(0) == 0);                                                        /* SENS OFF catches nothing */
    port[P_SENS] = 3.f; play(2, tone); CHECK(cuts(0) == 1);
    port[P_SENS] = 0.f; tone_hz[0] = 2000; play(4, tone);
    CHECK(cuts(0) == 1 && fabs(a->lane[0].notch[0].hz - 1000) < 2);              /* ... and keeps the cuts that are there */

    rig(3); port[P_DEPTH] = 6.f; tone_hz[0] = 1000; play(4, tone);
    CHECK(a->lane[0].notch[0].depth == 6.f && a->lane[0].notch[0].wide == WIDE_MAX);   /* at full depth it widens, twice at most */

    rig(3); tone_hz[0] = 1000; play(3, tone); tone_hz[0] = 0;                    /* LOCK: the cut stays */
    play(60, tone); CHECK(cuts(0) == 1 && a->lane[0].notch[0].depth == 18.f);
    port[P_HOLD] = 1.f; play(1, tone);                                           /* 5 s: let go — it was caught 61 s ago */
    CHECK(cuts(0) == 1 && a->lane[0].notch[0].depth < 18.f);                     /* it comes back up, 3 dB a second */
    play(7, tone); CHECK(cuts(0) == 0);

    rig(3); tone_hz[0] = 1000; tone_hz[1] = 3000; play(3, tone);
    CHECK(cuts(0) == 1 && cuts(1) == 1);
    port[P_CLEAR] = 1.f; tone_hz[0] = tone_hz[1] = 0; play(0.2, tone);
    CHECK(cuts(0) == 0 && cuts(1) == 0 && port[P_CLEAR] == 0.f && port[P_COUNT] == 0.f);   /* CLEAR; the button comes back */
}

static void the_encoders(void)
{
    rig(3); play(0.3, NULL);
    CHECK(a->set == SET_SENS);
    turn(P_ENC2, 1); CHECK(a->sens == 4 && port[P_SENS] == 4.f);                 /* a step a gesture, and the host is told */
    turn(P_ENC2, 3); CHECK(a->sens == 5);
    turn(P_ENC2, -1); turn(P_ENC2, -1); turn(P_ENC2, -1); turn(P_ENC2, -1); turn(P_ENC2, -1); turn(P_ENC2, -1);
    CHECK(a->sens == 0 && port[P_SENS] == 0.f);
    turn(P_ENC1, 1); CHECK(a->set == SET_DEPTH && a->sens == 0);                 /* moving to a setting changes nothing */
    turn(P_ENC2, 1); CHECK(a->depth_max == 21.f && port[P_DEPTH] == 21.f);
    turn(P_ENC1, 1); CHECK(a->set == SET_HOLD);
    turn(P_ENC2, 1); CHECK(a->hold == 1 && port[P_HOLD] == 1.f);
    turn(P_ENC1, 2); CHECK(a->set == SET_HOLD);                                  /* the ring stops at its ends */
    port[P_DEPTH] = 12.f; play(0.5, NULL); CHECK(a->depth_max == 12.f);           /* the page's own knob still sets it */
    port[P_SENS] = 3.f; tone_hz[0] = 1000; tone_hz[1] = 0; play(3, tone); CHECK(cuts(0) == 1);
    tone_hz[0] = 0; turn(P_ENC3, -1); CHECK(cuts(0) == 0);                       /* encoder 3: CLEAR, whichever way */
}

static void the_picture(void)
{
    rig(3); show(); play(0.5, NULL);
    CHECK(bands > 0 && count(0, SK_TOP_RULE, 128, 1) == 128 && count(0, SK_FOOT_Y, 128, 1) == 128);
    CHECK(count(AX_X0, SK_ROW_Y + 2, AX_W, 1) == AX_W && count(AX_X0, SK_ROW_Y + LANE_H + 2, AX_W, 1) == AX_W);   /* the two axes */
    CHECK(count(0, SK_ROW_Y + 3, 128, STALK + 1) == count(0, SK_ROW_Y + 3, 9, STALK + 1));   /* nothing hangs: only the lane's number is there */
    shot("quiet");
    tone_hz[0] = 440; tone_hz[1] = 0; play(0.6, tone); shot("first");
    CHECK(count(98, 54, 30, 10) > 150 && count(0, SK_ROW_Y, 8, 10) > 50);         /* HOWL is lit, and so is the lane that caught it */
    play(3, tone);
    { const int x = ax_x(440.0); CHECK(count(x, SK_ROW_Y + 3, 1, STALK) >= 9 && count(x, SK_ROW_Y + LANE_H + 3, 1, STALK) == 0); }   /* the cut hangs at 440 Hz, on lane 1 only */
    tone_hz[1] = 3000; play(3, tone); shot("two");
    tone_hz[0] = tone_hz[1] = 0; play(2, tone);
    CHECK(count(98, 54, 30, 10) == 0);                                          /* HOWL goes out; the cuts stay */
    turn(P_ENC1, 2); shot("hold");
    turn(P_ENC3, 1); CHECK(count(SK_CELL_X[2], 0, SK_CELL_W, SK_TOP_H) > 200);   /* CLEAR flashes */
    shot("clear");
}

int main(void)
{
    a_howl_is_caught();
    music_is_left_alone();
    a_bare_steady_sine_is_cut_too();
    the_settings();
    the_encoders();
    the_picture();
    if (a) cleanup(a);
    return checks_done("test_antilarsen");
}

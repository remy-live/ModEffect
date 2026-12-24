/* test_balance.c — Balance on this machine, under the sanitizers: the plugin whole (its functions are
   static), a host that grants port changes, and a screen that receives the bands.
   With BAL_SHOTS=dir the pictures of the last test are left there as .pbm. */
#include "../src/balance.c"
#include "check.h"
#include <math.h>

#define BLOCK 128
static Balance* b;
static float port[N_PORTS];
static float in[3][BLOCK], out[3][BLOCK];
static float amp[3]; static double hz[3] = { 220.0, 330.0, 440.0 }, ph[3];
static int bands, mangled;

static LV2_ControlInputPort_Change_Status host_sets(LV2_ControlInputPort_Change_Request_Handle h, uint32_t index, float value)
{
    (void)h; port[index] = value; return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS;
}
static void host_draws(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y, uint16_t wd, uint16_t ht, const uint8_t* bits)
{
    (void)h; (void)w; (void)bits; ++bands;
    CHECK(x % 8 == 0 && y % 8 == 0 && x + wd <= 128 && y + ht <= 64 && ht <= 8);
}
static void rig(void)
{
    static LV2_ControlInputPort_Change_Request ask = { NULL, host_sets };
    static ALABS_HMI_WidgetDraw draw;
    static const LV2_Feature f_ask = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &ask };
    static const LV2_Feature f_draw = { ALABS_HMI__WidgetDraw, &draw };
    static const LV2_Feature* const features[] = { &f_ask, &f_draw, NULL };
    draw.size = sizeof draw; draw.handle = NULL; draw.draw_bitmap = host_draws;
    if (b) cleanup(b);
    b = (Balance*)instantiate(NULL, 48000.0, NULL, features);
    memset(port, 0, sizeof port);
    port[P_ENC1] = port[P_ENC2] = port[P_ENC3] = 0.5f; port[P_TARGET] = -18.f;
    for (int i = 0; i < N_PORTS; ++i) connect_port(b, (uint32_t)i, &port[i]);
    for (int i = 0; i < 3; ++i) { connect_port(b, (uint32_t)(P_IN1 + 2 * i), in[i]); connect_port(b, (uint32_t)(P_OUT1 + 2 * i), out[i]); amp[i] = 0.f; }
    bands = 0;
}
static void secs(double s)
{
    for (int n = (int)(48000.0 * s / BLOCK); n > 0; --n) {
        for (int l = 0; l < 3; ++l) for (int i = 0; i < BLOCK; ++i) { in[l][i] = amp[l] * (float)sin(ph[l]); ph[l] += 2.0 * 3.14159265358979 * hz[l] / 48000.0; }
        run(b, BLOCK);
        for (int l = 0; l < 3; ++l) if (memcmp(in[l], out[l], sizeof in[l])) ++mangled;
    }
}
static void turn(int p, int notches)
{
    for (int k = notches < 0 ? -notches : notches; k > 0; --k) { port[p] += notches > 0 ? 0.005f : -0.005f; secs(0.09); }
    secs(0.2);
}
static float rms_amp(float db) { return (float)(sqrt(2.0) * pow(10.0, db / 20.0)); }   /* the sine whose RMS is db */
static int lit(int x, int y) { return (b->scr.cur[y * RU_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1; }
static int count(int x, int y, int w, int h) { int n = 0; for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) n += lit(i, j); return n; }
static void show(void) { static const ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), 128, 64, ALABS_HMI_PixelFormat_Mono1 }; widget_shown(b, SP_SYMBOL, (ALABS_HMI_Widget)1, &area); }
static void shot(const char* name)
{
    const char* dir = getenv("BAL_SHOTS"); char file[256]; FILE* fp;
    if (!dir) return;
    snprintf(file, sizeof file, "%s/%s.pbm", dir, name);
    fp = fopen(file, "wb"); if (!fp) return;
    fprintf(fp, "P4\n128 64\n"); fwrite(b->scr.cur, 1, RU_BYTES, fp); fclose(fp);
}

static void the_maths(void)
{
    for (double x = 1e-9; x < 1e6; x *= 3.7) CHECK(fabs(sm_log(x) - log(x)) < 1e-9);
    for (double x = -30.0; x < 30.0; x += 0.37) CHECK(fabs(sm_exp(x) / exp(x) - 1.0) < 1e-10);
    for (double x = -20.0; x < 20.0; x += 0.113) { double s, c; sm_sincos(x, &s, &c); CHECK(fabs(s - sin(x)) < 1e-10 && fabs(c - cos(x)) < 1e-10); }
    for (double x = 1e-6; x < 1e6; x *= 7.3) CHECK(fabs(sm_sqrt(x) / sqrt(x) - 1.0) < 1e-12);
    CHECK(fabs(sm_db_pow(0.5) + 3.0103) < 1e-4 && fabs(sm_from_db(-6.0) - 0.501187) < 1e-5);
}

static void now_reads_the_level(void)
{
    rig(); amp[0] = rms_amp(-18.f); amp[1] = rms_amp(-12.f); secs(3.0);
    CHECK(fabsf(port[P_LVL1] + 18.f) < 0.1f && fabsf(port[P_LVL2] + 12.f) < 0.1f);
    CHECK(port[P_LVL3] == -90.f);                                              /* nothing on MIX */
    CHECK(fabsf(port[P_DIFF] - 6.f) < 0.15f);                                   /* the voice is 6 dB over the guitar */
    CHECK(fabsf(b->lane[0].peak_db + 15.f) < 0.1f);                             /* a sine peaks 3 dB over its RMS */
    CHECK(port[P_OVER] == 0.f);
    amp[0] = 0.f; secs(1.0);
    CHECK(port[P_LVL1] < -30.f && fabsf(b->lane[0].peak_db + 15.f) < 0.1f);     /* NOW follows; the peak is still held */
    secs(4.0);
    CHECK(port[P_LVL1] == -90.f && b->lane[0].peak_db < -40.f && port[P_DIFF] == 0.f);   /* then it falls; no balance without a guitar */
}

static void song_skips_the_silences(void)
{
    rig(); port[P_VIEW] = 1.f; amp[0] = rms_amp(-20.f); secs(2.0);
    amp[0] = 0.f; secs(6.0);                                                    /* three times as much silence as music */
    CHECK(b->view == VIEW_SONG && fabsf(port[P_LVL1] + 20.f) < 0.2f);
    amp[0] = rms_amp(-14.f); secs(2.0);                                         /* as long at -14 as at -20: the mean of the powers */
    CHECK(fabsf(port[P_LVL1] - (float)(10.0 * log10((pow(10.0, -2.0) + pow(10.0, -1.4)) / 2.0))) < 0.2f);
    CHECK(fabsf(b->lane[0].peak_db + 11.f) < 0.1f);                             /* the highest peak of the song */
    CHECK(fabs(b->song_s - 10.0) < 0.05);
}

static void over_and_reset(void)
{
    rig(); amp[2] = 1.2f; secs(0.5); amp[2] = 0.1f; secs(0.5);
    CHECK(port[P_OVER] == 1.f && b->lane[2].over && !b->lane[0].over);          /* it stays until RESET */
    port[P_RESET] = 1.f; secs(0.2);
    CHECK(port[P_OVER] == 0.f && port[P_RESET] == 0.f && b->song_s < 0.5);      /* the button comes back by itself */
    amp[2] = 1.2f; secs(0.5); amp[2] = 0.1f; secs(0.3); CHECK(port[P_OVER] == 1.f);
    turn(P_ENC3, -1); CHECK(port[P_OVER] == 0.f);                               /* encoder 3, whichever way */
    amp[2] = 1.2f; secs(0.5); amp[2] = 0.1f; secs(0.3);
    turn(P_ENC3, 2); CHECK(port[P_OVER] == 0.f);
}

static void the_encoders(void)
{
    rig(); secs(0.3);
    CHECK(b->set == SET_VIEW && b->view == VIEW_NOW);
    turn(P_ENC2, 1); CHECK(b->view == VIEW_SONG && port[P_VIEW] == 1.f);         /* VIEW: right is SONG, and the host is told */
    turn(P_ENC2, 3); CHECK(b->view == VIEW_SONG);
    turn(P_ENC2, -1); CHECK(b->view == VIEW_NOW && port[P_VIEW] == 0.f);
    turn(P_ENC1, 1); CHECK(b->set == SET_TARGET && b->view == VIEW_NOW);         /* moving to a setting changes nothing */
    turn(P_ENC2, 4); CHECK(b->target_db == -14.f && port[P_TARGET] == -14.f);
    turn(P_ENC2, 40); CHECK(b->target_db == TARGET_MAX);
    turn(P_ENC2, -60); CHECK(b->target_db == TARGET_MIN && port[P_TARGET] == TARGET_MIN);
    port[P_TARGET] = -20.f; secs(0.5); CHECK(b->target_db == -20.f);             /* the page's own knob still sets it */
    turn(P_ENC1, 3); CHECK(b->set == SET_TARGET);                                /* the ring stops at its ends */
    turn(P_ENC1, -1); CHECK(b->set == SET_VIEW);
    port[P_ENC2] = 0.9f; secs(0.3); CHECK(b->view == VIEW_NOW);                  /* a jump is the host moving the port, not a hand */
}

static void the_picture(void)
{
    rig(); show(); amp[0] = rms_amp(-18.f); amp[1] = rms_amp(-15.f); amp[2] = rms_amp(-12.f); secs(2.0);
    CHECK(bands > 0);
    CHECK(count(0, SK_TOP_RULE, 128, 1) == 128 && count(0, SK_FOOT_Y, 128, 1) == 128);
    CHECK(count(0, 0, SK_CELL_W, SK_TOP_H) > 200);                              /* the setting in hand is lit */
    {   /* the bars grow with the level: -18, -15, -12 */
        const int g = count(23, 14, 72, 1), v = count(23, 24, 72, 1), m = count(23, 34, 72, 1);
        CHECK(g < v && v < m && abs(g - 48) <= 3);                               /* -18 dB of 54 on 72 columns, the target line and the peak tick aside */
    }
    CHECK(count(98, 54, 30, 10) == 0);                                          /* no OVER */
    shot("now");
    turn(P_ENC2, 1); secs(1.0); shot("song");
    amp[2] = 1.3f; secs(0.3); amp[2] = rms_amp(-12.f); secs(0.5);
    CHECK(count(98, 54, 30, 10) > 150 && count(0, 31, 20, 9) > 100);            /* OVER is lit, and so is the name of the lane */
    shot("over");
    turn(P_ENC1, 1); turn(P_ENC2, 3); shot("target");
    turn(P_ENC3, 1); CHECK(count(SK_CELL_X[2], 0, SK_CELL_W, SK_TOP_H) > 200);  /* RESET flashes */
    shot("reset");
    amp[0] = amp[1] = amp[2] = 0.f; secs(6.0); shot("silence");
    widget_hidden(b, (ALABS_HMI_Widget)1);
    { const int n = bands; amp[0] = 0.3f; secs(1.0); CHECK(bands == n); }       /* hidden: nothing is sent */
    show(); { const int n = bands; secs(0.2); CHECK(bands >= n + 8); }           /* shown again: the whole picture */
}

int main(void)
{
    the_maths();
    now_reads_the_level();
    song_skips_the_silences();
    over_and_reset();
    the_encoders();
    the_picture();
    CHECK(mangled == 0);                                                        /* every lane came out as it went in */
    if (b) cleanup(b);
    return checks_done("test_balance");
}

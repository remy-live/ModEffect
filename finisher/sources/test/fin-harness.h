/* fin-harness.h — l'hôte minimal des tests de Finisher, partagé par ses deux éditions (test_finisher.c,
   test_finishersub.c) : le plugin entier est inclus, ses ports sont de simples flottants, la demande de
   changement de port est exaucée, et un écran reçoit les bandes d'image. */
#ifndef FIN_HARNESS_H
#define FIN_HARNESS_H
#include "../src/finisher.c"
#include "check.h"
#include <math.h>

#define BLOCK 128
static Finisher *f;
static float port[N_PORTS];
static float in1[BLOCK], in2[BLOCK], out1[BLOCK], out2[BLOCK];
static double phase;
static float amp1 = 0.25f, amp2 = 0.25f;
static int bands;

static LV2_ControlInputPort_Change_Status host_sets(LV2_ControlInputPort_Change_Request_Handle h, uint32_t index, float value)
{
    (void)h; port[index] = value; return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS;
}
static void host_draws(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y, uint16_t wd, uint16_t ht, const uint8_t *bits)
{
    (void)h; (void)w; (void)bits;
    ++bands;
    CHECK(x % 8 == 0 && y % 8 == 0 && x + wd <= 128 && y + ht <= 64 && ht <= 8);
}
/* le dossier du bundle que le plugin croit habiter (NULL : aucun, rien ne touche au disque), et un worker
   qui fait le travail tout de suite */
static const char *rig_path;
static LV2_Worker_Status host_schedules(LV2_Worker_Schedule_Handle h, uint32_t size, const void *data)
{
    (void)h; return work(f, NULL, NULL, size, data);
}
static void rig(void)
{
    static LV2_Worker_Schedule sched = { NULL, host_schedules };
    static const LV2_Feature f_sched = { LV2_WORKER__schedule, &sched };
    static LV2_ControlInputPort_Change_Request ask = { NULL, host_sets };
    static ALABS_HMI_WidgetDraw draw;
    static const LV2_Feature f_ask = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &ask };
    static const LV2_Feature f_draw = { ALABS_HMI__WidgetDraw, &draw };
    static const LV2_Feature *const features[] = { &f_ask, &f_draw, &f_sched, NULL };
    static const struct { int p; float v; } dflt[] = {
        { P_LOWCUT, 20 }, { P_MIDFREQ, 800 }, { P_BODYFREQ, 150 }, { P_GATE, -90 }, { P_FAV, 1 }, { P_INPUT, 1 },
        { P2_LOWCUT, 20 }, { P2_MIDFREQ, 800 }, { P2_BODYFREQ, 150 }, { P2_GATE, -90 },
        { P_NAV, 0.5f }, { P_ADJUST, 0.5f }, { P_ENC1, 0.5f }, { P_ENC2, 0.5f }, { P_ENC3, 0.5f } };
    draw.size = sizeof draw; draw.handle = NULL; draw.draw_bitmap = host_draws;
    if (f) { free(f); f = NULL; }
    f = (Finisher *)instantiate(NULL, 48000.0, rig_path, features);
    memset(port, 0, sizeof port);
    for (unsigned i = 0; i < sizeof dflt / sizeof dflt[0]; i++) port[dflt[i].p] = dflt[i].v;
    for (int i = 0; i < N_PORTS; i++) connect_port(f, (uint32_t)i, &port[i]);
    connect_port(f, P_IN, in1); connect_port(f, P_IN2, in2); connect_port(f, P_OUT, out1); connect_port(f, P_OUT2, out2);
    activate(f);
    amp1 = amp2 = 0.25f; bands = 0;
}
static float peak1, peak2;
static int not_a_number;
static void secs(double s)
{
    peak1 = peak2 = 0.f;
    for (int n = (int)(48000.0 * s / BLOCK); n > 0; n--) {
        for (int i = 0; i < BLOCK; i++) { in1[i] = amp1 * (float)sin(phase); in2[i] = amp2 * (float)sin(phase * 1.5); phase += 2.0 * 3.14159265358979 * 440.0 / 48000.0; }
        run(f, BLOCK);
        for (int i = 0; i < BLOCK; i++) {
            const float a = fabsf(out1[i]), b = fabsf(out2[i]);
            if (!(a == a && b == b)) ++not_a_number;
            if (a > peak1) peak1 = a;
            if (b > peak2) peak2 = b;
        }
    }
}
static void press(int p) { port[p] = 1.f; secs(0.08); port[p] = 0.f; secs(0.1); }
static void turn(int p, int notches)
{
    for (int k = notches < 0 ? -notches : notches; k > 0; k--) { port[p] += notches > 0 ? 0.005f : -0.005f; secs(0.09); }
    secs(0.2);
}
static int lit(int x, int y) { return (f->scr.cur[y * FS_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1; }
static int count(int x, int y, int w, int h) { int n = 0; for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) n += lit(i, j); return n; }
static void show(void) { static const ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), 128, 64, ALABS_HMI_PixelFormat_Mono1 }; widget_shown(f, FS_SYMBOL, (ALABS_HMI_Widget)1, &area); }

/* avec FIN_SHOTS=dossier, shot("nom") y laisse l'écran en .pbm, pour le regarder */
static void shot(const char *name)
{
    const char *dir = getenv("FIN_SHOTS");
    char file[256];
    FILE *fp;
    if (!dir) return;
    snprintf(file, sizeof file, "%s/%s.pbm", dir, name);
    fp = fopen(file, "wb"); if (!fp) return;
    fprintf(fp, "P4\n128 64\n");
    for (int y = 0; y < 64; ++y) fwrite(f->scr.cur + y * FS_STRIDE, 1, 16, fp);
    fclose(fp);
}
#endif

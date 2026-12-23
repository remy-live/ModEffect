/* Bench for VOICE SCREEN: a host with the aLabs WidgetDraw feature, two
   fullscreen widgets, the kx change request, the worker, and a sung
   phrase. Three jobs:
     1. snapshots: drive the gestures through the ports, show page 1 or
        page 2, and write the device's picture as PBM (voice-shot-N.pbm)
     2. a random session: hammer every port, switch pages, under ASan
     3. measures: bytes per second to the screen, frames, render time
   Built with -DVOICE_SCREEN; includes voice.c like test_voice.c does. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "voice.c"

static int echec = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("  ECHEC: %s\n", msg); echec = 1; } } while (0)

/* ---- the device: two areas, each 128x64 Mono1, with a "shown" handle ---- */
typedef struct { uint8_t px[VS_H][VS_W]; int shown; long sends, bytes; } Area;
static Area area[2];
static int n_draw_calls = 0;

static void f_draw(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y,
                   uint16_t wd, uint16_t ht, const uint8_t* bits)
{
    (void)h;
    Area* a = (w == (ALABS_HMI_Widget)&area[0]) ? &area[0] : (w == (ALABS_HMI_Widget)&area[1]) ? &area[1] : NULL;
    n_draw_calls++;
    CHECK(a != NULL, "draw on an unknown widget handle");
    if (!a) return;
    CHECK(a->shown, "draw on a hidden widget");
    CHECK(x + wd <= VS_W && y + ht <= VS_H, "draw outside the area");
    a->sends++;
    {
        const int stride = (wd + 7) / 8;
        a->bytes += stride * ht;
        for (int j = 0; j < ht; j++) for (int i = 0; i < wd; i++) {
            const int X = x + i, Y = y + j;
            if (X >= VS_W || Y >= VS_H) continue;
            a->px[Y][X] = bits ? ((bits[j * stride + (i >> 3)] >> (7 - (i & 7))) & 1) : 0;
        }
    }
}
static ALABS_HMI_WidgetDraw draw_feature = { sizeof(ALABS_HMI_WidgetDraw), NULL, f_draw };
static LV2_Feature feat_draw = { ALABS_HMI__WidgetDraw, &draw_feature };

/* ---- URID map ---- */
static char uris[32][128]; static int n_uris = 0;
static LV2_URID f_map(LV2_URID_Map_Handle h, const char* uri)
{ (void)h; for (int i = 0; i < n_uris; ++i) if (!strcmp(uris[i], uri)) return (LV2_URID)(i + 1);
  if (n_uris >= 32) { return 0; } strncpy(uris[n_uris], uri, 127); return (LV2_URID)(++n_uris); }
static LV2_URID_Map map_feature = { NULL, f_map };
static LV2_Feature feat_map = { LV2_URID__map, &map_feature };

/* ---- the bench ---- */
typedef struct {
    const LV2_Descriptor* d; LV2_Handle h;
    uint32_t n_ch, n_audio, bloc;
    float* in[2]; float* out[2]; float ctl[CTL_COUNT];
    double sr, phase, t;
    int singing;
} Banc;
static Banc* B = NULL;

static LV2_ControlInputPort_Change_Status
f_request(LV2_ControlInputPort_Change_Request_Handle h, uint32_t index, float value)
{ (void)h; if (!B || index < B->n_audio) return LV2_CONTROL_INPUT_PORT_CHANGE_ERR_INVALID_INDEX;
  { const uint32_t i = index - B->n_audio; if (i >= (uint32_t)CTL_COUNT) return LV2_CONTROL_INPUT_PORT_CHANGE_ERR_INVALID_INDEX;
    B->ctl[i] = value; return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS; } }
static LV2_ControlInputPort_Change_Request portreq_feature = { NULL, f_request };
static LV2_Feature feat_portreq = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &portreq_feature };
static LV2_Worker_Status f_schedule(LV2_Worker_Schedule_Handle h, uint32_t size, const void* data)
{ (void)h; const LV2_Worker_Interface* w = (const LV2_Worker_Interface*)B->d->extension_data(LV2_WORKER__interface);
  return w->work(B->h, NULL, NULL, size, data); }
static LV2_Worker_Schedule sched_feature = { NULL, f_schedule };
static LV2_Feature feat_sched = { LV2_WORKER__schedule, &sched_feature };
static const LV2_Feature* features[] = { &feat_map, &feat_portreq, &feat_sched, &feat_draw, NULL };

static const ALABS_HMI_WidgetNotification* notif;

static void show(int p)
{
    ALABS_HMI_WidgetArea ar = { sizeof(ALABS_HMI_WidgetArea), VS_W, VS_H, ALABS_HMI_PixelFormat_Mono1 };
    for (int q = 0; q < 2; q++) if (area[q].shown) { area[q].shown = 0; notif->widget_hidden(B->h, (ALABS_HMI_Widget)&area[q]); }
    if (p < 0) return;
    memset(area[p].px, 0, sizeof(area[p].px));
    area[p].shown = 1;
    notif->widget_shown(B->h, p == 0 ? "page1" : "page2", (ALABS_HMI_Widget)&area[p], &ar);
}

static void tourner(Banc* b)
{
    const uint32_t n = b->bloc;
    for (uint32_t i = 0; i < n; i++) {
        double env = 0.0;
        const double ph = fmod(b->t, 6.0);
        if (b->singing) {
            if (ph < 2.6) env = 0.5 + 0.3 * sin(b->t * 7.1) * sin(b->t * 2.3);
            else if (ph < 3.1) env = 0.1;
            else if (ph < 5.0) env = 0.45 + 0.4 * fabs(sin(b->t * 4.6));
            else env = 0.02;
        }
        b->phase += 220.0 / b->sr;
        if (b->phase >= 1.0) b->phase -= 1.0;
        {
            const float x = (float)(env * (0.6 * sin(2 * M_PI * b->phase) + 0.3 * sin(4 * M_PI * b->phase) + 0.1 * sin(6 * M_PI * b->phase)));
            for (uint32_t c = 0; c < b->n_ch; c++) b->in[c][i] = x;
        }
        b->t += 1.0 / b->sr;
    }
    b->d->run(b->h, n);
    for (uint32_t c = 0; c < b->n_ch; c++) for (uint32_t i = 0; i < n; i++) CHECK(isfinite(b->out[c][i]), "non-finite output");
}
static void run_s(Banc* b, double s) { const int nb = (int)(s * b->sr / b->bloc + 0.5); for (int i = 0; i < nb; i++) tourner(b); }

static void ouvrir(Banc* b, double sr, uint32_t bloc)
{
    remove("voice-slots.bin");
    memset(b, 0, sizeof(*b)); B = b;
    b->d = lv2_descriptor(0); b->h = b->d->instantiate(b->d, sr, ".", features);
    b->n_ch = 1; b->n_audio = 2; b->bloc = bloc; b->sr = sr; b->singing = 1;
    for (uint32_t c = 0; c < b->n_ch; c++) {
        b->in[c] = calloc(bloc, sizeof(float)); b->out[c] = calloc(bloc, sizeof(float));
        b->d->connect_port(b->h, c, b->in[c]); b->d->connect_port(b->h, b->n_ch + c, b->out[c]);
    }
    for (int i = 0; i < (int)CTL_COUNT; i++) { b->ctl[i] = ctl_spec[i].def; b->d->connect_port(b->h, b->n_audio + i, &b->ctl[i]); }
    b->d->activate(b->h);
    notif = (const ALABS_HMI_WidgetNotification*)b->d->extension_data(ALABS_HMI__WidgetNotification);
    CHECK(notif && notif->widget_shown && notif->widget_hidden, "no WidgetNotification");
    while (((Voice*)b->h)->settle_left) tourner(b);
}
static void fermer(Banc* b) { show(-1); b->d->deactivate(b->h); b->d->cleanup(b->h); for (uint32_t c = 0; c < b->n_ch; c++) { free(b->in[c]); free(b->out[c]); } }

/* gestures */
static void press(Banc* b, int ctl, double s) { b->ctl[ctl] = 1.0f; run_s(b, s); b->ctl[ctl] = 0.0f; run_s(b, 0.05); }
static void cran(Banc* b, int ctl, int sens) { b->ctl[ctl] += 0.005f * sens; run_s(b, 0.25); }
static void clic(Banc* b, int ctl) { b->ctl[ctl] = b->ctl[ctl] > 0.5f ? 0.0f : 1.0f; tourner(b); tourner(b); }

static void shot(int p, const char* name)
{
    char fn[64]; FILE* f;
    run_s(B, 0.12);                               /* let the frame go out */
    snprintf(fn, sizeof(fn), "voice-shot-%s.pbm", name);
    f = fopen(fn, "w");
    fprintf(f, "P1\n%d %d\n", VS_W, VS_H);
    for (int y = 0; y < VS_H; y++) { for (int x = 0; x < VS_W; x++) fputc(area[p].px[y][x] ? '1' : '0', f); fputc('\n', f); }
    fclose(f);
    printf("  %s\n", fn);
}

static int lit(int p) { int n = 0; for (int y = 0; y < VS_H; y++) for (int x = 0; x < VS_W; x++) n += area[p].px[y][x]; return n; }

int main(void)
{
    Banc b;
    printf("VOICE SCREEN bench, %s\n", (const char*)build_tag);

    /* ---- 1. snapshots ---- */
    ouvrir(&b, 48000.0, 256);
    b.ctl[CTL_PROGRAM] = 8;                       /* BALLAD */
    run_s(&b, 0.3);
    show(0);
    run_s(&b, 1.0);
    CHECK(lit(0) > 300, "page 1 drawn");
    shot(0, "p1-double");
    press(&b, CTL_NAV, 0.1); press(&b, CTL_NAV, 0.1); press(&b, CTL_NAV, 0.1);   /* -> GRILLE */
    run_s(&b, 0.5);
    CHECK(((Voice*)b.h)->fx_point == FX_GRILLE, "three short NAV = GRILLE");
    press(&b, CTL_VALIDATE, 0.1);                 /* on */
    cran(&b, CTL_FX_ENC1, 1); cran(&b, CTL_FX_ENC1, 1);                        /* -> TONE */
    cran(&b, CTL_FX_ENC2, 1); cran(&b, CTL_FX_ENC2, 1); cran(&b, CTL_FX_ENC2, 1);
    cran(&b, CTL_FX_ENC3, -1); cran(&b, CTL_FX_ENC3, -1);
    run_s(&b, 0.4);
    shot(0, "p1-grille");
    press(&b, CTL_NAV, 1.0);                      /* long: previous = PITCH */
    run_s(&b, 0.4);
    CHECK(((Voice*)b.h)->fx_point == FX_PITCH, "long NAV = previous");
    shot(0, "p1-pitch");
    press(&b, CTL_NAV, 0.1); press(&b, CTL_NAV, 0.1); press(&b, CTL_NAV, 0.1);  /* -> DELAY */
    run_s(&b, 0.4);
    CHECK(((Voice*)b.h)->fx_point == FX_DELAY, "at DELAY");
    b.ctl[CTL_NAV] = 1.0f; run_s(&b, 1.0);        /* held: the tap */
    CHECK(((Voice*)b.h)->tap_mode == 1, "tap armed");
    shot(0, "p1-tap");
    b.ctl[CTL_NAV] = 0.0f; run_s(&b, 0.1);
    press(&b, CTL_VALIDATE, 0.05); run_s(&b, 0.5); press(&b, CTL_VALIDATE, 0.05);
    run_s(&b, 0.2);
    printf("  tapped: %.0f ms (expected ~600)\n", (double)((Voice*)b.h)->tap_ms);
    CHECK(fabs(((Voice*)b.h)->tap_ms - 600.0) < 40.0, "two taps = 600 ms");
    press(&b, CTL_NAV, 0.1); run_s(&b, 0.2);      /* leave the tap */
    CHECK(((Voice*)b.h)->tap_mode == 0, "NAV leaves the tap");
    CHECK(((Voice*)b.h)->fx_point == FX_DELAY, "and stays on DELAY");
    /* click of encoder 2: the pointed setting back to the program */
    cran(&b, CTL_FX_ENC2, 1); cran(&b, CTL_FX_ENC2, 1); run_s(&b, 0.1);
    CHECK(((Voice*)b.h)->ctl_mine[CTL_DELAY_TIME] == 1u, "turned: mine");
    clic(&b, CTL_P1_CLK2); run_s(&b, 0.2);
    CHECK(((Voice*)b.h)->ctl_mine[CTL_DELAY_TIME] == 0u, "click enc 2: back to the program");
    shot(0, "p1-banner");
    /* the other clicks do nothing */
    { Voice* v = (Voice*)b.h; const int fs = v->fx_state;
      clic(&b, CTL_P1_CLK1); clic(&b, CTL_P1_CLK3); run_s(&b, 0.2);
      CHECK(v->fx_state == fs, "clicks 1 and 3 do nothing"); }
    /* locks on the pedal: off -> no LOCK line; on -> LOCK line at the end */
    {
        Voice* v = (Voice*)b.h;
        for (int k = 0; k < 6; k++) cran(&b, CTL_FX_ENC1, 1);       /* to the end of DELAY's list */
        CHECK(vs_sel_of(&v->scr, FX_DELAY) == vs_nrows(FX_DELAY) - 1, "option off: no LOCK line");
        b.ctl[CTL_LOCK_FOOT] = 1.0f; run_s(&b, 0.1);
        cran(&b, CTL_FX_ENC1, 1);
        CHECK(vs_sel_of(&v->scr, FX_DELAY) == vs_nrows(FX_DELAY), "option on: the LOCK line");
        cran(&b, CTL_FX_ENC2, 1); run_s(&b, 0.2);
        CHECK(lock_on(v, 10), "encoder 2 right on LOCK = DELAY locked");
        shot(0, "p1-lock");
        cran(&b, CTL_FX_ENC2, -1); run_s(&b, 0.2);
        CHECK(!lock_on(v, 10), "left = PROGRAM");
        b.ctl[CTL_LOCK_FOOT] = 0.0f; run_s(&b, 0.1);
    }

    /* page 2: blocks */
    show(1);
    run_s(&b, 0.5);
    CHECK(lit(1) > 300, "page 2 drawn");
    {
        Voice* v = (Voice*)b.h;
        shot(1, "p2-program");
        /* encoder 2 on PROGRAM: next programs */
        { const int pr = v->program; cran(&b, CTL_ENC_PARAM, 1); cran(&b, CTL_ENC_PARAM, 1); run_s(&b, 0.1);
          CHECK(v->program == pr + 2, "enc 2 on PROGRAM = program +2"); shot(1, "p2-list"); }
        run_s(&b, 2.0);
        /* encoder 1 to PRESENCE (row 14), encoder 2 turns it */
        for (int k = 0; k < 11; k++) cran(&b, CTL_ENC_SLOT, 1);
        { const VsRow* rows[VS_ROWS2_MAX]; vs_rows2(v, rows);
          CHECK(rows[v->scr.row2]->arg == CTL_PRESENCE, "enc 1 walks to PRESENCE"); }
        { const float p0 = param_read(v, CTL_PRESENCE); cran(&b, CTL_ENC_PARAM, 1); cran(&b, CTL_ENC_PARAM, 1); run_s(&b, 0.1);
          CHECK(param_read(v, CTL_PRESENCE) > p0, "enc 2 turns PRESENCE");
          CHECK(v->ctl_mine[CTL_PRESENCE] == 1u, "and it is mine"); }
        shot(1, "p2-presence");
        /* encoder 3 = volume */
        { const float o0 = param_read(v, CTL_OUTPUT); cran(&b, CTL_ENC_VALUE, -1); cran(&b, CTL_ENC_VALUE, -1); run_s(&b, 0.1);
          CHECK(param_read(v, CTL_OUTPUT) < o0, "enc 3 = VOLUME"); }
        /* click enc 2 = back to the program */
        clic(&b, CTL_P2_CLK2); run_s(&b, 0.2);
        CHECK(v->ctl_mine[CTL_PRESENCE] == 0u, "click enc 2 on page 2: back to the program");
        /* locks option on page 2 */
        b.ctl[CTL_LOCK_FOOT] = 1.0f; run_s(&b, 0.1);
        { const VsRow* rows[VS_ROWS2_MAX]; const int n = vs_rows2(v, rows); int want = 0;
          for (int k = 0; k < n; k++) if (rows[k]->kind == 3 && rows[k]->arg == 3) want = k;
          while (v->scr.row2 < want) cran(&b, CTL_ENC_SLOT, 1);
          while (v->scr.row2 > want) cran(&b, CTL_ENC_SLOT, -1); }
        { const VsRow* rows[VS_ROWS2_MAX]; vs_rows2(v, rows);
          CHECK(rows[v->scr.row2]->kind == 3 && rows[v->scr.row2]->arg == 3, "option on: LOCK EQ after AIR"); }
        cran(&b, CTL_ENC_PARAM, 1); run_s(&b, 0.2);
        CHECK(lock_on(v, 3), "LOCK EQ = MINE");
        shot(1, "p2-lock");
        cran(&b, CTL_ENC_PARAM, -1); b.ctl[CTL_LOCK_FOOT] = 0.0f; run_s(&b, 0.2);
        /* SAVE TO into U1 from page 2's own switches */
        press(&b, CTL_NEXT_USER, 1.0); run_s(&b, 0.1);
        CHECK(v->scr.save_mode == 1, "USER held = SAVE TO");
        shot(1, "p2-saveto");
        press(&b, CTL_NEXT_USER, 0.1); run_s(&b, 0.3);
        CHECK(v->user[0].filled == 1u && v->program == N_PROGRAM, "USER short = OK, on U1");
        run_s(&b, 1.6);
        /* name it: encoder 1 back to NAME, encoder 2 opens the editor */
        for (int k = 0; k < 30; k++) cran(&b, CTL_ENC_SLOT, -1);
        cran(&b, CTL_ENC_SLOT, 1); run_s(&b, 0.1);
        CHECK(v->scr.row2 == 1, "on NAME");
        cran(&b, CTL_ENC_PARAM, 1); run_s(&b, 0.1);
        CHECK(v->page_mode == 1, "enc 2 on NAME = editor");
        for (int k = 0; k < 19; k++) cran(&b, CTL_ENC_PARAM, 1);   /* S */
        cran(&b, CTL_ENC_SLOT, 1);
        cran(&b, CTL_ENC_PARAM, 1);                                /* A */
        run_s(&b, 0.2);
        shot(1, "p2-editor");
        press(&b, CTL_NEXT_USER, 0.1); run_s(&b, 0.3);             /* USER = OK */
        CHECK(v->page_mode == 0, "USER closes the editor");
        printf("  name: '%s'\n", v->user[0].name);
        CHECK(v->user[0].name[0] == 'S' && v->user[0].name[1] == 'A', "name SA");
        /* BROWSE cancels the editor */
        cran(&b, CTL_ENC_PARAM, 1); run_s(&b, 0.1);
        CHECK(v->page_mode == 1, "editor again");
        press(&b, CTL_FAV_BROWSE, 0.1); run_s(&b, 0.2);
        CHECK(v->page_mode == 0 && v->user[0].name[0] == 'S', "BROWSE cancels, name kept");
        run_s(&b, 1.6);
    }
    /* ---- both screens on ONE page: NAV/VALIDATE follow the screen ---- */
    {
        Voice* v = (Voice*)b.h;
        const int fx_avant = v->fx_point;
        CHECK(v->scr.route == 1, "SOUNDS shown: route = 1");
        b.ctl[CTL_USER_SLOT] = 3.0f;
        press(&b, CTL_NAV, 1.0); run_s(&b, 0.2);          /* = USER held: SAVE TO */
        CHECK(v->scr.save_mode == 1 && v->fx_point == fx_avant, "held NAV under SOUNDS opens SAVE TO");
        cran(&b, CTL_ENC_VALUE, -1); run_s(&b, 0.2);
        CHECK(v->scr.save_mode == 0, "encoder 3 left cancels");
        { const int sw_avant = v->sw_state[fx_switch[v->fx_point]];
          press(&b, CTL_VALIDATE, 0.1); run_s(&b, 0.2);
          CHECK(v->sw_state[fx_switch[v->fx_point]] == sw_avant, "under SOUNDS, VALIDATE does not flip the effect"); }
        show(0); run_s(&b, 0.3);
        CHECK(v->scr.route == 0, "EFFECTS shown: route = 0");
        { const int f = v->fx_point; press(&b, CTL_NAV, 0.1); run_s(&b, 0.2);
          CHECK(v->fx_point == (f + 1) % (int)FX_N, "under EFFECTS, NAV = next effect"); }
        show(1); run_s(&b, 0.3);
    }
    show(-1); run_s(&b, 0.5);
    CHECK(((Voice*)b.h)->scr.was_visible == 0, "hidden");
    show(0); run_s(&b, 0.5);
    CHECK(lit(0) > 300, "page 1 again after a hide");
    fermer(&b);

    /* ---- the gate against mic hiss (Remy, 2026-11-14) ---- */
    ouvrir(&b, 48000.0, 256);
    show(1); run_s(&b, 0.5);
    {
        Voice* v = (Voice*)b.h;
        CHECK(ctl_spec[CTL_GATE].max == 0.0f, "screen edition: gate up to 0 dB");
        CHECK(v->program == 0 && param_read(v, CTL_GATE) <= -79.5f, "MANUAL: gate OFF");
        for (int k = 0; k < 4; k++) cran(&b, CTL_ENC_SLOT, 1);       /* PROGRAM NAME INGAIN LOWCUT GATE */
        { const VsRow* rows[VS_ROWS2_MAX]; vs_rows2(v, rows);
          CHECK(rows[v->scr.row2]->arg == CTL_GATE, "on GATE"); }
        shot(1, "p2-gate-off");
        b.singing = 1; run_s(&b, 1.0);
        for (int k = 0; k < 30; k++) cran(&b, CTL_ENC_PARAM, 1);      /* threshold up */
        printf("  gate %.0f dB, meter %.1f dB\n", (double)param_read(v, CTL_GATE), (double)lin_to_db(v->gate_meter > 1e-5f ? v->gate_meter : 1e-5f));
        b.singing = 0; run_s(&b, 1.0);
        CHECK(v->gate_is_open == 0, "silence: gate SHUT");
        shot(1, "p2-gate-shut");
        b.singing = 1; b.t = 0.0; run_s(&b, 0.4);
        CHECK(v->gate_is_open == 1, "singing: gate OPEN");
        shot(1, "p2-gate-open");
    }
    fermer(&b);

    /* ---- Remy's cases: fresh bundle, CRUNCH tweaked, stored into U2 ---- */
    ouvrir(&b, 48000.0, 256);
    show(1); run_s(&b, 0.5);
    {
        Voice* v = (Voice*)b.h;
        int crunch = -1;
        press(&b, CTL_NAV, 0.1); run_s(&b, 0.05);
        CHECK(v->scr.msg_t > 0.0, "fresh: USER with no favourite says so");
        run_s(&b, 2.0);
        for (int k = 0; k < N_PROGRAM; k++) { char lab[12]; if (!strcmp(program_label(v, k, lab, sizeof(lab)), "CRUNCH")) { crunch = k; break; } }
        b.ctl[CTL_PROGRAM] = (float)crunch; run_s(&b, 0.3);
        CHECK(v->program == crunch, "on CRUNCH");
        for (int k = 0; k < 11; k++) cran(&b, CTL_ENC_SLOT, 1);
        cran(&b, CTL_ENC_PARAM, 1); cran(&b, CTL_ENC_PARAM, 1);
        { const float heard = param_read(v, CTL_PRESENCE);
          press(&b, CTL_NAV, 1.0); run_s(&b, 0.1);
          CHECK(v->scr.save_mode == 1 && v->program == crunch, "SAVE TO, sound unmoved");
          cran(&b, CTL_ENC_SLOT, 1); run_s(&b, 0.1);
          CHECK(v->scr.save_pick == 1, "U2 picked");
          press(&b, CTL_NAV, 0.1); run_s(&b, 0.3);
          CHECK(v->user[1].filled == 1u && v->program == N_PROGRAM + 1, "stored in U2, on U2");
          CHECK(fabsf(param_read(v, CTL_PRESENCE) - heard) < 1e-4f, "tweak kept");
          shot(1, "p2-saved-u2"); }
        /* naming off a favourite: badge slot */
        b.ctl[CTL_PROGRAM] = 0.0f; run_s(&b, 0.3);
        b.ctl[CTL_PROGRAM] = (float)crunch; run_s(&b, 0.3);
        CHECK(v->program == crunch, "back on CRUNCH");
        b.ctl[CTL_USER_SLOT] = 4.0f; run_s(&b, 0.1);
        for (int k = 0; k < 30; k++) cran(&b, CTL_ENC_SLOT, -1);
        cran(&b, CTL_ENC_SLOT, 1); cran(&b, CTL_ENC_PARAM, 1); run_s(&b, 0.1);
        CHECK(v->page_mode == 1, "editor off a favourite");
        for (int k = 0; k < 4; k++) cran(&b, CTL_ENC_PARAM, 1);   /* D */
        press(&b, CTL_NAV, 0.1); run_s(&b, 0.3);
        CHECK(v->user[3].name[0] == 'D' && v->user[3].filled == 1u, "named and stored in the badge slot U4");
    }
    fermer(&b);

    /* ---- 2. random session ---- */
    {
        unsigned seed = (unsigned)time(NULL);
        long before;
        double secs = 0.0;
        printf("random session, seed %u\n", seed);
        srand(seed);
        ouvrir(&b, 48000.0, 256);
        show(0);
        before = area[0].bytes;
        for (int step = 0; step < 6000; step++) {
            const int r = rand() % 100;
            if (r < 30) {           /* a switch */
                static const int sw[] = { CTL_NAV, CTL_VALIDATE, CTL_NEXT_USER, CTL_FAV_BROWSE, CTL_TAP, CTL_SAVE, CTL_AB, CTL_FX, CTL_MUTE };
                const int c = sw[rand() % 9];
                b.ctl[c] = (rand() & 1) ? 1.0f : 0.0f;
            } else if (r < 70) {    /* an encoder */
                static const int en[] = { CTL_FX_ENC1, CTL_FX_ENC2, CTL_FX_ENC3, CTL_ENC_SLOT, CTL_ENC_PARAM, CTL_ENC_VALUE };
                const int c = en[rand() % 6];
                b.ctl[c] += 0.005f * (float)((rand() % 7) - 3);
                if (b.ctl[c] < 0) { b.ctl[c] = 0; } if (b.ctl[c] > 1) { b.ctl[c] = 1; }
            } else if (r < 85) {    /* a click */
                const int c = CTL_P1_CLK1 + rand() % 6;
                b.ctl[c] = b.ctl[c] > 0.5f ? 0.0f : 1.0f;
            } else if (r < 92) {    /* any control */
                const int c = rand() % CTL_COUNT;
                if (!is_output_ctl(c)) b.ctl[c] = ctl_spec[c].min + (ctl_spec[c].max - ctl_spec[c].min) * (float)rand() / (float)RAND_MAX;
            } else if (r < 96) {    /* the page */
                const int p = rand() % 3 - 1;
                show(p);
            } else {
                b.singing = rand() & 1;
            }
            { const double d = 0.02 + 0.2 * (double)rand() / (double)RAND_MAX; run_s(&b, d); secs += d; }
        }
        printf("  %.0f s simulated, %ld bytes to page 1 (%.0f B/s while shown), %d draw calls\n",
               secs, area[0].bytes - before, (double)(area[0].bytes - before) / secs, n_draw_calls);
        fermer(&b);
    }
    printf(echec ? "TESTS FAILED\n" : "ALL OK\n");
    return echec;
}

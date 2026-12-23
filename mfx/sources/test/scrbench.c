/* Bench of MFX's drawn screen (BUILD48).
 *
 *   ./test/scrbench <dir>    writes a .pgm per state into <dir> and checks:
 *     - the device picture (changed only by draw_bitmap) reaches the wanted one
 *     - no rectangle outside the area, no draw on a dead handle
 *     - no label/value/unit/bar and no firmware popup while the widget is shown
 *     - the whole text screen comes back when it goes
 *     - the bitmap rate stays under the budget
 *   then a long random session (under ASan/UBSan).
 */
#include "scrbench_head.inc"
#include <time.h>

static const ALABS_HMI_WidgetNotification *wn;
static int handle_tok[8], htok = 0;
static ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), MS_W, MS_H, ALABS_HMI_PixelFormat_Mono1 };
static const char *outdir = ".";
static double vis_ms = 0; static long vis_bytes0 = 0;

static void show(void)
{
    live = &handle_tok[(htok++) % 8];
    wn->widget_shown(plug, "screen", live, &area);
}
static void hide(void)
{
    wn->widget_hidden(plug, live);
    live = NULL;
}
static void turn(int port, int n, double gap_ms)
{
    int dir = n < 0 ? -1 : 1;
    for (int i = 0; i < (n < 0 ? -n : n); ++i) {
        ctl[port] += 0.01f * dir;
        if (ctl[port] < 0) ctl[port] = 0;
        if (ctl[port] > 1) ctl[port] = 1;
        run_ms(gap_ms, 0, 0);
    }
}
static int diff_pixels(void)
{
    int n = 0;
    for (int y = 0; y < MS_H; y++) for (int x = 0; x < MS_W; x++) {
        int want = (plug->scr.cur[y * MS_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1;
        if (want != devimg[y][x]) n++;
    }
    return n;
}
static void save(const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.pgm", outdir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P5\n%d %d\n255\n", MS_W, MS_H);
    for (int y = 0; y < MS_H; y++) for (int x = 0; x < MS_W; x++) fputc(devimg[y][x] ? 255 : 0, f);
    fclose(f);
}
/* run, let it settle, check the device caught up, save */
static void shot(const char *name, double ms)
{
    run_ms(ms, 0, 0);
    int d = diff_pixels();
    CHECK(d == 0, "%s: device picture differs from the wanted one by %d pixels", name, d);
    save(name);
}
static void set_slot(int s) { set_sel(plug, s); plug->display_dirty = true; }

static double render_us(void)
{
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < 50; i++) ms_render(&plug->scr, plug);
    clock_gettime(CLOCK_MONOTONIC, &b);
    return ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e3 / 50.0;
}
static double worst_us = 0;
static void cost(void) { double u = render_us(); if (u > worst_us) worst_us = u; }

int main(int argc, char **argv)
{
    if (argc > 1) outdir = argv[1];

    /* -------- a session: shown, every face, hidden -------- */
    setup(48000);
    wn = (const ALABS_HMI_WidgetNotification *)extension_data(ALABS_HMI__WidgetNotification);
    CHECK(wn && wn->widget_shown && wn->widget_hidden, "the widget notification is exported");
    CHECK(plug->scr.draw == &wdraw, "the drawing feature is taken");
    assign_all(1);
    long pop0 = popup.count;

    show();
    plug->hello_done = false;                  /* the build popup comes while the screen is ours */
    long txt0 = total_text_msgs;
    vis_bytes0 = draw_bytes; double t0 = mock_ms;
    run_ms(200, 0, 0);
    CHECK(draws > 0, "the first frame goes out");
    CHECK(diff_pixels() == 0, "the first frame is whole");

    /* the build popup, drawn */
    run_ms(300, 0, 0);
    CHECK(popup.count == pop0, "no firmware popup while the screen is ours");
    CHECK(plug->scr.msg_t > 0.0, "the build popup is drawn as a banner");
    shot("09_popup_build", 50);
    run_ms(2200, 0, 0);

    /* effects */
    set_slot(FX_DRIVE); tap(P_DRIVE_ON, 60);
    shot("01_drive_on", 1200); cost();
    set_slot(FX_FUZZ); shot("02_fuzz_off", 1200); cost();
    set_slot(FX_CHORUS); tap(P_CHORUS_ON, 60); shot("03_chorus_on", 1200); cost();
    set_slot(FX_DELAY); tap(P_DELAY_ON, 60); shot("04_delay_on", 1200); cost();
    set_slot(FX_SOLO); shot("05_solo", 1200);
    set_slot(FX_TREM); tap(P_TREM_ON, 60); shot("06_trem_on", 1200);
    set_slot(FX_OCTAVE); shot("07_octave", 1200);
    set_slot(SLOT_REVERB); plug->rev_on = true; plug->display_dirty = true; shot("08_reverb_on", 1200); cost();

#ifndef MFX_SCREEN_ED
    /* page 2: the back of the pedal comes up */
    set_slot(FX_DELAY); run_ms(1200, 0, 0);
    turn(P_ENC5, 3, 40);
    CHECK(plug->scr.pg_hold > 0.0, "a page-2 encoder brings page 2 up");
    shot("10_page2_delay", 400);
    turn(P_ENC4, 2, 60);
    shot("10b_page2_delay_enc4", 400);
    run_ms(3600, 0, 0);
    CHECK(plug->scr.pg == 0.0f, "page 2 goes back down by itself");
    turn(P_ENC6, 2, 40);
    shot("11_page2_chain", 400);
    turn(P_ENC6, -2, 40);
    run_ms(3600, 0, 0);
    set_slot(SLOT_AMP); run_ms(1200, 0, 0);
    turn(P_ENC4, 5, 60);
    shot("18_page2_amp", 400);
    run_ms(3600, 0, 0);

#endif
    /* moving between effects, the three ways (port screen_nav) */
    set_slot(FX_DRIVE); run_ms(1500, 0, 0);
    ctl[P_SCREEN_NAV] = 0;
    tap(P_NAV, 60); run_ms(120, 0, 0);
    CHECK(plug->scr.zoom < 1.0f, "zoom: NAV steps back to the chain");
    save("13_nav_board");
    tap(P_NAV, 60); run_ms(120, 0, 0); save("14_nav_glide");
    run_ms(600, 0, 0); save("15_nav_zoomin");
    shot("16_nav_zoomed", 900);
    CHECK(plug->scr.zoom >= 1.0f, "zoom: it zooms back in once the cursor rests");
    ctl[P_SCREEN_NAV] = 1;
    tap(P_NAV, 60); run_ms(80, 0, 0);
    CHECK(plug->scr.scr_t > 0.0, "scroll: NAV slides the pedals");
    save("17_scroll_mid");
    shot("17b_scrolled", 900);
    ctl[P_SCREEN_NAV] = 2;
    tap(P_NAV, 60);
    CHECK(plug->scr.zoom >= 1.0f && plug->scr.scr_t == 0.0, "direct: no movement");
    shot("17c_direct", 300);
    ctl[P_SCREEN_NAV] = 0;

#ifdef MFX_SCREEN_ED
    /* ---- two switches, three encoders (BUILD52) ---- */
    ctl[P_SCREEN_NAV] = 0;
    set_slot(FX_DELAY); run_ms(1500, 0, 0);
    press(P_NAV); run_ms(700, 0, 0); release(P_NAV); run_ms(100, 0, 0);
    CHECK(plug->sel == slot_step(plug, FX_DELAY, -1), "2sw: switch 1 held = previous (sel %d)", plug->sel);
    tap(P_NAV, 60); run_ms(1200, 0, 0);
    CHECK(plug->sel == FX_DELAY, "2sw: switch 1 = next");
    /* ---- BUILD55: switch 2 held = TAP on DELAY / TREM, PAIR elsewhere,
       ALL EFFECTS on TUNER; page 2 = the button under an encoder ---- */
    press(P_VALIDATE); run_ms(500, 0, 0);
    CHECK(plug->hold_what == HOLD_TEMPO, "2sw: holding switch 2 on DELAY announces TEMPO (%d)", plug->hold_what);
    shot("60_2sw_hold", 0);
    run_ms(400, 0, 0); release(P_VALIDATE); run_ms(400, 0, 0);
    CHECK(!plug->back && plug->sel == FX_DELAY && plug->tap_mode, "2sw: switch 2 held on DELAY = tap, front kept");
    { const bool on0 = plug->fx_on[FX_DELAY];
      tap(P_VALIDATE, 40); run_ms(460, 0, 0); tap(P_VALIDATE, 40); run_ms(200, 0, 0);
      CHECK(plug->fx_on[FX_DELAY] == on0, "2sw: in tap, switch 2 taps and does not toggle");
      CHECK(plug->dl_time_target_ms > 450 && plug->dl_time_target_ms < 560, "2sw: the tap sets the tempo (%.0f ms)", plug->dl_time_target_ms); }
    shot("60b_2sw_tap", 300);
    press(P_VALIDATE); run_ms(900, 0, 0); release(P_VALIDATE); run_ms(300, 0, 0);
    CHECK(!plug->tap_mode, "2sw: held again, the tap closes");
    ctl[P_PAGE2] = 1.0f - ctl[P_PAGE2]; run_ms(400, 0, 0);
    CHECK(plug->back, "page2: the button turns the pedal round");
    { int x0 = plug->extra_sel_of[FX_DELAY];
      turn(P_ENC1, 1, 80);
      CHECK(plug->extra_sel_of[FX_DELAY] != x0, "2sw: on the back, encoder 1 chooses the line"); }
    { const ParamSpec *xs = extra_at(plug, plug->extra_sel_of[FX_DELAY] % extra_count(plug)); float v0 = plug->pval[xs->port];
      turn(P_ENC2, 3, 80);
      CHECK(plug->pval[xs->port] != v0, "2sw: encoder 2 sets its value (%s)", xs->label); }
    shot("61_2sw_back_delay", 600);
    {   /* the chain lines after the fine settings (BUILD53) */
        const int nx = extra_count(plug);
        while (back_row_eff(plug) != nx) turn(P_ENC1, 1, 80);
        shot("65_back_chain_line", 400);
        turn(P_ENC1, 1, 80);                          /* CYCLE */
        turn(P_ENC2, -1, 80);
        CHECK(!slot_visible(plug, FX_DELAY), "back: CYCLE line hides the effect");
        shot("66_back_hidden", 400);
        turn(P_ENC2, 1, 80);
        CHECK(slot_visible(plug, FX_DELAY), "back: and shows it again");
        turn(P_ENC1, 1, 80);                          /* LOOPER */
        turn(P_ENC2, -1, 80); run_ms(100, 0, 0);
        CHECK(ctl[P_FOLLOW0 + FX_DELAY] < 0.5f || plug->follow_shown[FX_DELAY] == 1, "back: LOOPER line frees the effect");
        turn(P_ENC2, 1, 80); run_ms(100, 0, 0);
        ctl[P_FOLLOW0 + FX_DELAY] = 1.0f;
        while (back_row_eff(plug) != 0) turn(P_ENC1, 1, 80);
    }
    run_ms(9000, 0, 0);
    CHECK(plug->back, "page2: the back stays open while you play");
    ctl[P_PAGE2] = 1.0f - ctl[P_PAGE2]; run_ms(500, 0, 0);
    CHECK(!plug->back, "page2: pressed again, the front comes back");
    ctl[P_PAGE2] = 1.0f - ctl[P_PAGE2]; run_ms(300, 0, 0);
    tap(P_NAV, 60); run_ms(800, 0, 0);
    CHECK(!plug->back && ctl[P_PAGE2] < 0.5f, "page2: switch 1 leaves the back, the port follows (%.0f)", ctl[P_PAGE2]);
    set_slot(FX_DELAY); run_ms(800, 0, 0);
    ctl[P_PAGE2] = 1.0f - ctl[P_PAGE2]; run_ms(300, 0, 0);
    CHECK(plug->back, "page2: and the button still turns it round after");
    ctl[P_PAGE2] = 1.0f - ctl[P_PAGE2]; run_ms(300, 0, 0);
    set_slot(SLOT_AMP); run_ms(1500, 0, 0);
    ctl[P_PAGE2] = 1.0f - ctl[P_PAGE2]; run_ms(300, 0, 0);
    CHECK(plug->back && !plug->amp_pick, "page2: on the amp, the back, no amp-pick mode");
    { int a0 = plug->amp_cur;
      while (extra_at(plug, plug->extra_sel_of[SLOT_AMP] % extra_count(plug))->port != P_AMP_VOICE) turn(P_ENC1, 1, 80);
      turn(P_ENC2, 2, 120);
      CHECK(plug->amp_cur != a0, "2sw: the AMP line of the back changes the amp (%d -> %d)", a0, plug->amp_cur); }
    shot("62_2sw_back_amp", 900);
    tap(P_NAV, 60);
    CHECK(!plug->back, "2sw: the next effect shows its front");
    run_ms(1500, 0, 0);
    { int ps = plug->pair_state; ctl[P_PAIR_MODE] = 1 - ctl[P_PAIR_MODE]; run_ms(100, 0, 0);
      CHECK(plug->pair_state == ps, "2sw: the old pair contact does nothing"); }
    /* the pair, as in MFX: held on an effect that has no tempo (the amp too) */
    set_slot(SLOT_AMP); run_ms(1500, 0, 0);
    press(P_VALIDATE); run_ms(500, 0, 0);
    CHECK(plug->hold_what == HOLD_PAIR, "pair: holding switch 2 on the amp announces PAIR (%d)", plug->hold_what);
    run_ms(400, 0, 0); release(P_VALIDATE); run_ms(300, 0, 0);
    CHECK(plug->pair_state == PAIR_PICK1 && !plug->back, "pair: switch 2 held on the amp opens the pair");
    shot("69_pair_pick1", 300);
    tap(P_VALIDATE, 60); run_ms(200, 0, 0);            /* switch 1 will drive the amp */
    set_slot(FX_DRIVE); run_ms(300, 0, 0);
    tap(P_VALIDATE, 60); run_ms(200, 0, 0);            /* switch 2 the drive */
    CHECK(plug->pair_state == PAIR_LIVE, "pair: two picks, the pair is live (%d)", plug->pair_state);
    { const bool d0 = plug->fx_on[FX_DRIVE];
      tap(P_VALIDATE, 60); run_ms(200, 0, 0);
      CHECK(plug->fx_on[FX_DRIVE] != d0, "pair: switch 2 toggles its effect"); }
    shot("69b_pair_live", 300);
    press(P_VALIDATE); run_ms(500, 0, 0);
    CHECK(plug->hold_what == HOLD_NAVMODE, "pair: held again announces NAV (%d)", plug->hold_what);
    run_ms(400, 0, 0); release(P_VALIDATE); run_ms(300, 0, 0);
    CHECK(plug->pair_state == PAIR_OFF, "pair: held again, it closes");
    set_slot(SLOT_TUNER); run_ms(1500, 0, 0);
    shot("63_2sw_tuner_idle", 300);
    press(P_VALIDATE); run_ms(500, 0, 0);
    CHECK(plug->hold_what == HOLD_BACK, "tuner: holding switch 2 announces PAGE 2 (%d)", plug->hold_what);
    run_ms(400, 0, 0); release(P_VALIDATE);
    shot("64_2sw_back_tuner", 600);
    CHECK(plug->back, "tuner: switch 2 held opens ALL EFFECTS");
    {   /* calling back a hidden effect from the tuner's list */
        chain_set(plug, FX_CHORUS, slot_live(plug, FX_CHORUS), false);
        CHECK(!slot_visible(plug, FX_CHORUS), "hub: chorus hidden for the test");
        while (plug->cfg_fx != FX_CHORUS) turn(P_ENC1, 1, 80);
        shot("67_hub_hidden", 400);
        turn(P_ENC2, 1, 80);
        CHECK(slot_visible(plug, FX_CHORUS), "hub: encoder 2 calls a hidden effect back");
        shot("68_hub_back", 400);
    }
    {   /* scenes (BUILD56): saved from the tuner's list, recalled by the list, the Tap held, the port */
        const bool d0 = plug->fx_on[FX_DRIVE];
        while (plug->cfg_fx != N_FX + 2) turn(P_ENC1, 1, 80);
        shot("69c_hub_scene", 400);
        turn(P_ENC2, 1, 80); run_ms(200, 0, 0);
        CHECK(scene_stored(plug, 0) && plug->scene_cur == 1, "scene: encoder 2 saves scene 1");
        CHECK(ctl[P_SCENE_MASK0] >= 512.0f, "scene: stored in its port, the pedalboard keeps it (%.0f)", ctl[P_SCENE_MASK0]);
        plug->fx_on[FX_DRIVE] = !d0; run_ms(100, 0, 0);
        turn(P_ENC3, 1, 80); run_ms(200, 0, 0);
        CHECK(plug->fx_on[FX_DRIVE] == d0, "scene: encoder 3 recalls it");
        turn(P_ENC1, 1, 80); turn(P_ENC2, 1, 80); run_ms(200, 0, 0);   /* scene 2, with drive the other way */
        plug->fx_on[FX_DRIVE] = !d0; turn(P_ENC2, 1, 80); run_ms(200, 0, 0);
        CHECK(scene_stored(plug, 1) && plug->scene_cur == 2, "scene: scene 2 saved");
        press(P_TAP); run_ms(1000, 0, 0); release(P_TAP); run_ms(200, 0, 0);
        CHECK(plug->scene_cur == 1 && plug->fx_on[FX_DRIVE] == d0, "scene: Tap held = the next saved scene (%d)", plug->scene_cur);
        ctl[P_SCENE] = 2; run_ms(200, 0, 0);
        CHECK(plug->scene_cur == 2 && plug->fx_on[FX_DRIVE] != d0, "scene: the Scene port recalls scene 2");
        ctl[P_SCENE] = 0; run_ms(100, 0, 0);
        while (plug->cfg_fx != FX_DRIVE) turn(P_ENC1, 1, 80);
    }
    press(P_VALIDATE); run_ms(900, 0, 0); release(P_VALIDATE); run_ms(400, 0, 0);
    set_slot(FX_DRIVE); run_ms(1500, 0, 0);
#endif

    /* ---- the looper's cut (BUILD53: 10 V = on, 0 V = cut) ---- */
    set_slot(FX_DRIVE); run_ms(1500, 0, 0);
    for (int k = 0; k <= N_FX + 1; ++k) ctl[P_FOLLOW0 + k] = (k == SLOT_AMP) ? 0.0f : 1.0f;
    if (!plug->fx_on[FX_DRIVE]) tap(P_DRIVE_ON, 60);
    if (plug->fx_on[FX_CHORUS]) tap(P_CHORUS_ON, 60);
    plug->amp_on = true; plug->rev_on = true; plug->display_dirty = true; run_ms(200, 0, 0);
    ctl[P_LOOP_CUT] = 0.0f; run_ms(200, 0, 0);
    CHECK(plug->cut_active && !plug->fx_on[FX_DRIVE] && !plug->rev_on, "cut: drive and reverb go off");
    CHECK(plug->amp_on, "cut: the amp, not following, stays on");
    shot("70_cut", 600);
    tap(P_CHORUS_ON, 60);                             /* switched on by foot during the cut */
    ctl[P_FOLLOW0 + FX_DELAY] = 1.0f;
    ctl[P_LOOP_CUT] = 1.0f; run_ms(200, 0, 0);
    CHECK(!plug->cut_active && plug->fx_on[FX_DRIVE] && plug->rev_on && plug->amp_on, "cut: back as they were");
    CHECK(plug->fx_on[FX_CHORUS], "cut: what the foot switched on during the cut stays on");
    if (plug->fx_on[FX_CHORUS]) tap(P_CHORUS_ON, 60);
    ctl[P_LOOP_CUT] = 0.0f; run_ms(100, 0, 0);
    ctl[P_FOLLOW0 + FX_DRIVE] = 0.0f; run_ms(100, 0, 0);
    CHECK(plug->fx_on[FX_DRIVE], "cut: a slot that stops following comes back at once");
    ctl[P_LOOP_CUT] = 1.0f; ctl[P_FOLLOW0 + FX_DRIVE] = 1.0f; run_ms(300, 0, 0);
    for (int i = 0; i < 40; i++) { ctl[P_LOOP_CUT] = (i & 1) ? 1.0f : 0.0f; run_ms(15, 0, 0); }   /* a CV chattering */
    ctl[P_LOOP_CUT] = 1.0f; run_ms(300, 0, 0);
    CHECK(plug->fx_on[FX_DRIVE] && plug->rev_on && !plug->cut_active, "cut: a chattering CV leaves things as they were");
    run_ms(2500, 0, 0);

    /* a held switch */
    press(P_VALIDATE); run_ms(1400, 0, 0);
    if (plug->hold_what != HOLD_NONE) shot("12_hold", 0);
    release(P_VALIDATE); run_ms(600, 0, 0);
    if (plug->pair_state != PAIR_OFF) {     /* the hold may have opened a pair: close it */
        plug->pair_state = PAIR_OFF; plug->display_dirty = true;
    }

    /* every amp, and a slide caught half way */
    set_slot(SLOT_AMP);
    run_ms(500, 0, 0);
    {
        int last = -1;
        for (int k = 0; k < AMP_ORDER_N; k++) {
            int v = AMP_ORDER[k];
            const char *n = amp_voice_name(v);
            char nm[64];
            if (n[strlen(n) - 1] == '-') continue;          /* the soft twins look the same */
            plug->amp_cur = v; plug->display_dirty = true;
            if (k == 2) {                                    /* the slide, mid-way */
                run_ms(130, 0, 0);
                save("20_amp_slide");
                CHECK(plug->scr.slide_t > 0.0, "an amp change slides");
            }
            snprintf(nm, sizeof nm, "2%d_amp_%s", k < 10 ? 1 : 2, n);
            for (char *p = nm; *p; ++p) if (*p >= 'A' && *p <= 'Z') *p += 32;
            shot(nm, 800); cost();
            last = v;
        }
        (void)last;
    }
    plug->amp_cur = AMP_FENDER; plug->amp_pick = true; plug->display_dirty = true;
    run_ms(900, 0, 0);
    plug->scr.tick = 0;  run_ms(40, 0, 0); save("30_amp_pick");
    plug->amp_pick = false; plug->display_dirty = true; run_ms(500, 0, 0);

    /* the tuner */
    set_slot(SLOT_TUNER); shot("40_tuner_idle", 500);
    tap(P_VALIDATE, 60);
    CHECK(plug->tuner_on, "VALIDATE starts the tuner");
    silent = 0; sig_amp = 0.3f; sig_hz = 440.0f;
    run_ms(1500, 0, 0); shot("41_tuner_a440", 400); cost();
    sig_hz = 432.0f; run_ms(1500, 0, 0); shot("42_tuner_flat", 400);
    sig_hz = 335.0f; run_ms(1500, 0, 0); shot("43_tuner_e_sharp", 400);
    silent = 1;
    set_slot(FX_DRIVE); run_ms(500, 0, 0);

    /* a pair, playing */
    plug->pair_state = PAIR_LIVE; plug->pair_nav = FX_DRIVE; plug->pair_val = SLOT_REVERB; plug->pair_last = SLOT_REVERB;
    plug->display_dirty = true;
    shot("50_pair_live", 500); cost();
    plug->pair_state = PAIR_OFF; plug->display_dirty = true; run_ms(300, 0, 0);

    CHECK(total_text_msgs == txt0, "no text sent while the screen is shown (%ld)", total_text_msgs - txt0);
    vis_ms = mock_ms - t0;
    {
        double budget = MS_BUCKET + MS_RATE_BPS * vis_ms / 1000.0;
        long b = draw_bytes - vis_bytes0;
        CHECK((double)b <= budget, "rate: %ld bytes in %.0f ms, budget %.0f", b, vis_ms, budget);
        printf("shown %.1f s: %ld bytes (%.0f B/s, budget %.0f), %ld draws, %u frames, %u skipped\n",
               vis_ms / 1000.0, b, b * 1000.0 / vis_ms, MS_RATE_BPS, draws, plug->scr.frames, plug->scr.skipped);
    }

    /* hidden: the firmware screen comes back whole */
    hide();
    long d0 = draws, t1 = total_text_msgs;
    run_ms(1500, 0, 0);
    CHECK(draws == d0, "nothing drawn once hidden");
    CHECK(total_text_msgs - t1 >= 12, "the text screen comes back (%ld msgs)", total_text_msgs - t1);
    CHECK(!strcmp(surf[D_NAV].label, plug->disp[D_NAV].label), "NAV label restored ('%s')", surf[D_NAV].label);

    /* shown again: a new handle, a whole first frame */
    memset(devimg, 0xAA, sizeof devimg);       /* unknown content on the device */
    for (int y = 0; y < MS_H; y++) for (int x = 0; x < MS_W; x++) devimg[y][x] &= 1;
    show(); run_ms(100, 0, 0);
    CHECK(diff_pixels() == 0, "a new showing repaints everything");
    teardown();

    /* -------- a long random session -------- */
    setup(48000);
    wn = (const ALABS_HMI_WidgetNotification *)extension_data(ALABS_HMI__WidgetNotification);
    assign_all(1);
    srand(48);
    show();
    {
        static const int P[] = { P_NAV, P_VALIDATE, P_DRIVE_ON, P_FUZZ_ON, P_CHORUS_ON, P_DELAY_ON, P_ENC1, P_ENC2, P_ENC3, P_ENC4, P_ENC5, P_ENC6 };
        long txt = total_text_msgs; int shown = 1;
        double tv = 0; long bv = draw_bytes;
        for (int i = 0; i < 4000; i++) {
            int p = P[rand() % 12], r = rand() % 100;
            if (p >= P_ENC1 && p <= P_ENC6) turn(p, (rand() % 7) - 3, 20);
            else tap(p, r < 80 ? 60 : 700 + rand() % 2200);
            if (rand() % 200 == 0) {
                if (shown) { hide(); shown = 0; } else { show(); shown = 1; txt = total_text_msgs; }
            }
            if (shown) {
                tv += 80;
                CHECK(total_text_msgs == txt, "random: text while shown");
                txt = total_text_msgs;
            }
            run_ms(20, 0, 0);
            if (fail > 10) break;
        }
        if (!shown) show();
        run_ms(2000, 0, 0);
        CHECK(diff_pixels() == 0, "random: the device catches up at rest");
        (void)tv; (void)bv;
    }
    CHECK(oob == 0, "no rectangle outside the area (%ld)", oob);
    CHECK(dead == 0, "no draw on a dead handle (%ld)", dead);
    printf("render: worst %.1f us per frame (native, -O1 + sanitizers)\n", worst_us);
    teardown();

    if (fail) { printf("\n%d FAILURE(S)\n", fail); return 1; }
    printf("\nSCREEN ALL OK\n");
    return 0;
}

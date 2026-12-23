/* test_trio.c — TRIO on this machine: the gestures of the two switches, the
   words of the screen, the page's name, a few facts measured on the picture.
   The whole plugin is included (its functions are static) and run with the
   least of a host: the ports on plain floats, and the one feature the feet
   need - the plugin asking for one of its own ports to be changed (that is
   how the mode chosen at the foot holds). No screen feature, no MIDI map. */
#include "../src/trio.c"
#include "check.h"

#define BLOCK 64
static Trio* t;
static float port[P_COUNT];
static float audio_in[BLOCK], audio_out[BLOCK];

static LV2_ControlInputPort_Change_Status host_sets(LV2_ControlInputPort_Change_Request_Handle h, uint32_t index, float value)
{
    (void)h;
    port[index] = value;
    return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS;
}
static void rig(void)
{
    static LV2_ControlInputPort_Change_Request ask = { NULL, host_sets };
    static const LV2_Feature f_ask = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &ask };
    static const LV2_Feature* const features[] = { &f_ask, NULL };
    int i;
    if (t) { free(t); t = NULL; }
    t = (Trio*)instantiate(NULL, 48000.0, "", features);
    memset(port, 0, sizeof port);
    port[P_TEMPO] = 100.0f; port[P_BARS] = 2.0f; port[P_SIG_NUM] = 4.0f; port[P_SIG_DEN] = 4.0f;
    port[P_MASTER] = 1.0f; port[P_SND_R] = 3.0f; port[P_FAV_SLOT] = 1.0f; port[P_ACC_HOLD] = 1.0f;
    for (i = 0; i < KIT_N; i++) port[snd_port_base(i)] = 0.8f, port[snd_port_base(i) + 1] = 1.0f;
    for (i = 0; i < P_COUNT; i++) connect_port(t, (uint32_t)i, &port[i]);
    connect_port(t, P_IN, audio_in); connect_port(t, P_OUT, audio_out);
    connect_port(t, P_MIDI_PERC, NULL); connect_port(t, P_MIDI_CHORD, NULL);
    connect_port(t, P_CLK_MIDI, NULL); connect_port(t, P_CLK_CV, NULL);
    activate(t);
}
static void secs(double s) { for (int n = (int)(48000.0 * s / BLOCK); n > 0; n--) run(t, BLOCK); }
static void press(int p, double held) { port[p] = 1.0f; secs(held); port[p] = 0.0f; secs(0.05); }

/* the picture, drawn without a host */
static uint8_t* draw(void) { ts_render(&t->scr, t); return t->scr.cur; }
static int lit(int x, int y) { return (t->scr.cur[y * TS_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1; }
static int count(int x, int y, int w, int h) { int n = 0; for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) n += lit(i, j); return n; }

static void choosing_switch(void)
{
    rig(); secs(0.2);
    CHECK(t->mode == M_PERCU && t->sub == SUB_MAIN && t->inst_l == 0);
    press(P_HIT_R, 0.05);                                  /* short: the next sound */
    CHECK(t->inst_l == 1 && t->sub == SUB_MAIN);

    /* held: nothing happens, the hold only says what release would do */
    port[P_HIT_R] = 1.0f;
    secs(0.1);  CHECK(t->r_stage == RS_NONE);
    secs(0.4);  CHECK(t->r_stage == RS_SHORT && t->r_fill > 0.15f && t->r_fill < 0.25f);
    secs(1.5);  CHECK(t->r_stage == RS_LONG && t->sub == SUB_MAIN);
    secs(1.5);  CHECK(t->r_stage == RS_MODE && t->mode == M_PERCU);
    port[P_HIT_R] = 0.0f; secs(0.05);                      /* let go after 3.5 s: the next mode */
    CHECK(t->mode == M_SEQ && t->r_stage == RS_NONE);

    rig(); secs(0.2);
    press(P_HIT_R, 5.5);                                   /* too long: nothing */
    CHECK(t->mode == M_PERCU && t->sub == SUB_MAIN && t->inst_l == 1);   /* the press itself stepped the sound */
    press(P_SW1, 1.6);                                     /* sw1 is the same switch */
    CHECK(t->sub == SUB_SELECT);
}

static void pair_of_sounds(void)
{
    rig(); secs(0.2);
    press(P_HIT_R, 1.6);                                   /* PAIR?: no pair locked yet, so choose */
    CHECK(t->sub == SUB_SELECT && t->inst_l == 1 && t->inst_r == 3);
    press(P_HIT_L, 0.05); CHECK(t->inst_l == 2);           /* each foot steps its own sound */
    press(P_HIT_L, 0.05); CHECK(t->inst_l == 4);           /* ... over the other foot's */
    press(P_HIT_R, 0.05); CHECK(t->inst_r == 5);
    port[P_HIT_L] = 1.0f; secs(1.6);                       /* the playing switch held: locked, while held */
    CHECK(t->sub == SUB_PAIRE && t->lock && t->lock_l == 4 && t->lock_r == 5);
    port[P_HIT_L] = 0.0f; secs(0.05);
    CHECK(t->inst_l == 4);                                 /* the release after a hold steps nothing */
    press(P_HIT_R, 1.6); CHECK(t->sub == SUB_SELECT);      /* CHOOSE */
    press(P_HIT_R, 1.6); CHECK(t->sub == SUB_PAIRE);       /* LOCK */
    press(P_HIT_L, 1.6); CHECK(t->sub == SUB_MAIN);        /* SOLO */
    port[P_SND_L] = 9.0f; secs(0.1); CHECK(t->inst_l == 9);
    press(P_HIT_R, 1.6);                                   /* PAIR again: the locked pair comes back */
    CHECK(t->sub == SUB_PAIRE && t->inst_l == 4 && t->inst_r == 5);

    /* a muted sound is stepped over */
    rig(); port[mute_port(1)] = 1.0f; secs(0.2);
    press(P_HIT_R, 0.05); CHECK(t->inst_l == 2);
    CHECK(next_but(t, 0, 2) == 3 && next_but(t, 15, 2) == 0);
}

static void words(void)
{
    char b[40];
    ts_fit(b, sizeof b, RU_F5, "BASS-CHRD", 47); CHECK(!strcmp(b, "BASS-CHRD"));    /* 44 wide */
    ts_fit(b, sizeof b, RU_F5, "BARS/CHORD", 47); CHECK(!strcmp(b, "BARS/CHOR"));
    ts_fit(b, sizeof b, RU_F5, NULL, 47); CHECK(!b[0]);
    ts_short4(b, sizeof b, "KICK AC"); CHECK(!strcmp(b, "KCAC"));
    ts_short4(b, sizeof b, "TAMB"); CHECK(!strcmp(b, "TAMB"));
    ts_short4(b, sizeof b, "COWBELL"); CHECK(!strcmp(b, "COWB"));
    ts_foot_word(b, sizeof b, 1, "KICK", "HIT", 61); CHECK(!strcmp(b, "KICK HIT"));
    ts_foot_word(b, sizeof b, 1, "SIDESTK", "HIT", 61); CHECK(!strcmp(b, "SIDESTK"));  /* ten letters: 64 wide */
    ts_foot_word(b, sizeof b, 1, "TAMB 2", "HIT", 61); CHECK(!strcmp(b, "TAMB 2 HIT"));
    ts_foot_word(b, sizeof b, 1, "", "READY", 61); CHECK(!strcmp(b, "READY"));
    ts_foot_word(b, sizeof b, 0, "KICK", "HIT", 61); CHECK(!b[0]);

    rig(); secs(0.2);
    CHECK(!strcmp(ts_long_word(t), "PAIR"));
    t->sub = SUB_PAIRE;  CHECK(!strcmp(ts_long_word(t), "CHOOSE"));
    t->sub = SUB_SELECT; CHECK(!strcmp(ts_long_word(t), "LOCK"));
    t->mode = M_SEQ; t->sub = SUB_MAIN; CHECK(!strcmp(ts_long_word(t), "TRANSP"));
    t->sub = SUB_TRANSPORT; CHECK(!strcmp(ts_long_word(t), "EDIT"));
    t->mode = M_FAV; t->sub = SUB_MAIN; CHECK(!strcmp(ts_long_word(t), "NONE"));       /* no favourite saved */
    t->fav[3].used = 1; CHECK(!strcmp(ts_long_word(t), "PAIR"));
    t->mode = M_RYTHME; t->sub = SUB_PAIRE; CHECK(!strcmp(ts_long_word(t), "STYLES"));
    t->mode = M_FAV; t->pend_mode = -1; CHECK(ts_next_mode(t) == M_PERCU);             /* the modes go round */
    t->pend_mode = M_SEQ; CHECK(ts_next_mode(t) == M_RYTHME);                          /* ... from the one that waits */
}

static void picture(void)
{
    rig(); secs(0.2); draw();
    CHECK(count(0, 9, RU_W, 1) == RU_W && count(0, SK_FOOT_Y, RU_W, 1) == RU_W);       /* the two rules */
    CHECK(count(0, 10, RU_W, 1) == 0);
    {   /* the solo page: the drawing of the sound, as the table has it, around (22, 36) */
        int same = 1;
        for (int y = 0; y < TI_H; y++) for (int x = 0; x < TI_W; x++)
            if (lit(x, 21 + y) != ((TRIO_ICON[0][y * TI_ROWB + (x >> 3)] >> (7 - (x & 7))) & 1)) same = 0;
        CHECK(same);
    }
    CHECK(count(0, TS_HEAD_Y, 28, 9) > 28 * 9 / 2);                                    /* the tab of the page's name */
    t->scr.fl_l = 0.1; draw();
    CHECK(count(0, 21, 45, 31) > 45 * 31 / 2);                                         /* the hit: the drawing inverted */
    CHECK(count(65, SK_FOOT_Y + 2, 63, 10) > 63 * 10 / 2 && count(1, SK_FOOT_Y + 2, 62, 10) < 62 * 10 / 2);  /* and the cell of the playing switch, on the right */
    t->scr.fl_l = 0.0;

    t->sub = SUB_SELECT; draw();                                                       /* two sounds: a bar between them, no head */
    CHECK(count(64, 11, 1, 40) == 40 && count(0, TS_HEAD_Y, 28, 9) < 28 * 9 / 2);
    t->msg = "LOCKED"; t->msg_t = 0.5; draw();                                         /* a message comes over them, on its tab */
    CHECK(count(RU_W - 33, TS_HEAD_Y, 33, 9) > 33 * 9 / 2 && count(0, 20, RU_W, 1) == 0);
    t->msg_t = 0.0;
    t->scr.fl_r = 0.1; draw();
    CHECK(count(0, 10, 64, 42) < 64 * 42 / 2);                                         /* while choosing, a press steps and lights nothing */
    t->sub = SUB_PAIRE; draw();
    CHECK(count(0, 10, 64, 42) > 64 * 42 / 2 && count(65, 10, 63, 42) < 63 * 42 / 2);  /* the pair: the half of the switch that hits, the choosing one on the left */
    t->scr.fl_r = 0.0; t->sub = SUB_MAIN;

    t->r_stage = RS_LONG; t->r_fill = 0.5f; draw();                                    /* held 1.5 s: LET GO on its own line, the cell half filled */
    CHECK(count(0, 41, RU_W, 1) == RU_W && count(0, 42, RU_W, 1) == 0);
    CHECK(count(1, SK_FOOT_Y + 2, 31, 10) > count(32, SK_FOOT_Y + 2, 31, 10) + 100);
    t->r_stage = RS_NONE;

    t->nav_show = 1.0; t->nav_sel = 0; draw();                                         /* the settings: the first pointed at, on its dark tab */
    CHECK(count(0, SK_ROW_Y, SK_NAME_W, SK_ROW_H) > SK_NAME_W * SK_ROW_H / 2);
    t->nav_sel = NAV_N - 1; draw();                                                    /* the last: the list stops, the tab is on the fourth line */
    CHECK(count(0, SK_ROW_Y + 3 * SK_ROW_H, SK_NAME_W, SK_ROW_H) > SK_NAME_W * SK_ROW_H / 2);
    t->nav_show = 0.0;

    {   /* the head: a middle that would touch the right word is not drawn */
        uint8_t fb[RU_BYTES]; RuCanvas c; int with, without;
        ru_begin(&c, fb, NULL); ts_head(&c, t, "", "A VERY LONG WORD", 0);
        t->scr.cur[0] = 0; memcpy(t->scr.cur, fb, RU_BYTES); without = count(0, TS_HEAD_Y, RU_W, 9);
        ru_begin(&c, fb, NULL); ts_head(&c, t, "BAR 1/2", "A VERY LONG WORD", 0);
        memcpy(t->scr.cur, fb, RU_BYTES); with = count(0, TS_HEAD_Y, RU_W, 9);
        CHECK(with == without);
        ru_begin(&c, fb, NULL); ts_head(&c, t, "BAR 1/2", "GO", 0);
        memcpy(t->scr.cur, fb, RU_BYTES); CHECK(count(40, TS_HEAD_Y, 60, 9) > 20);
    }
}

static void set_name(const char* s)
{
    for (int i = 0; i < TS_NAME_N; i++) port[P_PN1_0 + i] = i < (int)strlen(s) ? (float)s[i] : 0.0f;
}
static void page_name(void)
{
    rig(); secs(0.1);
    set_name("  my trio  "); port[P_PN_SHOW] = 1.0f; secs(0.05);
    CHECK(!strcmp(t->scr.tag.name, "MY TRIO") && t->scr.tag.show && t->scr.tag.fresh);
    draw();                                                                            /* the tab is up, hung from the top edge */
    CHECK(t->scr.tag.t > 0.0 && !t->scr.tag.fresh && t->scr.tag.kept && count(40, 0, 48, 10) > 48 * 10 / 2);
    set_name("BAD~NAME"); secs(0.05); CHECK(!strcmp(t->scr.tag.name, "BAD"));          /* a character the fonts do not have ends the name */
    draw();
    set_name(""); secs(0.05); CHECK(!t->scr.tag.name[0] && !t->scr.tag.fresh);         /* no name: nothing comes up */
    set_name("LATER"); port[P_PN_SHOW] = 0.0f; secs(0.05); draw();
    CHECK(t->scr.tag.t == 0.0 && count(40, 0, 48, 8) < 48 * 8 / 2);                    /* not asked for: no tab */
}

/* the pedalboard: what the plugin stores, given back to a fresh one */
static uint8_t kept[2][8192]; static size_t kept_n[2]; static LV2_URID kept_key[2]; static int kept_count;
static LV2_URID urid(LV2_URID_Map_Handle h, const char* uri)
{
    static char known[96][128]; static int n;
    (void)h;
    for (int i = 0; i < n; i++) if (!strcmp(known[i], uri)) return (LV2_URID)(i + 1);
    snprintf(known[n], sizeof known[n], "%s", uri);
    return (LV2_URID)(++n);
}
static LV2_State_Status keep(LV2_State_Handle h, uint32_t key, const void* v, size_t size, uint32_t type, uint32_t flags)
{
    (void)h; (void)type; (void)flags;
    if (kept_count >= 2 || size > sizeof kept[0]) return LV2_STATE_ERR_UNKNOWN;
    memcpy(kept[kept_count], v, size); kept_n[kept_count] = size; kept_key[kept_count++] = key;
    return LV2_STATE_SUCCESS;
}
static const void* give(LV2_State_Handle h, uint32_t key, size_t* size, uint32_t* type, uint32_t* flags)
{
    (void)h;
    for (int i = 0; i < kept_count; i++)
        if (kept_key[i] == key) { *size = kept_n[i]; *type = t->urid_chunk; *flags = 0; return kept[i]; }
    return NULL;
}
static void rig_with_map(void)
{
    static LV2_URID_Map map = { NULL, urid };
    static const LV2_Feature f_map = { LV2_URID__map, &map };
    static const LV2_Feature* const features[] = { &f_map, NULL };
    if (t) free(t);
    t = (Trio*)instantiate(NULL, 48000.0, "", features);
    activate(t);
}
static void pair_in_the_pedalboard(void)
{
    rig_with_map();
    t->lock = 1; t->lock_l = 4; t->lock_r = 9;
    kept_count = 0;
    CHECK(state_save(t, keep, NULL, 0, NULL) == LV2_STATE_SUCCESS && kept_count == 2);
    rig_with_map();                                        /* switched off and on */
    CHECK(!t->lock);
    CHECK(state_restore(t, give, NULL, 0, NULL) == LV2_STATE_SUCCESS);
    CHECK(t->lock && t->lock_l == 4 && t->lock_r == 9);
    kept[1][5] = 4;                                        /* a pair of twice the same sound is not one */
    CHECK(state_restore(t, give, NULL, 0, NULL) == LV2_STATE_SUCCESS && !t->lock);
    kept_count = 1;                                        /* a pedalboard saved by build 47: favourites, no pair */
    t->lock = 1;
    CHECK(state_restore(t, give, NULL, 0, NULL) == LV2_STATE_SUCCESS && !t->lock);
    rig_with_map(); kept_count = 0;                        /* no pair locked: nothing more is stored */
    CHECK(state_save(t, keep, NULL, 0, NULL) == LV2_STATE_SUCCESS && kept_count == 1);
}

int main(void)
{
    choosing_switch();
    pair_of_sounds();
    words();
    picture();
    page_name();
    pair_in_the_pedalboard();
    free(t);
    return checks_done("test_trio");
}

/* mfx-stage.h — the screen of MFX in the layout every pedal of the board shares
 * (BUILD58 and later), the one the Stage Looper draws:
 *
 *     rows  0..9    three cells, one per encoder: the name of what it sets
 *     rows 10..51   the body: the three values in figures, their bars, the effect
 *     rows 52..63   two cells, one per footswitch: what a press does
 *
 * Drawn with the looper's four fonts (stage-fonts.h). Included by mfx-screen.h,
 * after the pixel helpers and the readers of the plugin's state.
 */
#ifndef MFX_STAGE_H
#define MFX_STAGE_H
#include "remy-ui.h"

static int ms_follows(const Mfx* m, int sl);     /* mfx-screen.h, further down */
static void sg_pair_feet(MfxScreen* s, const Mfx* m);   /* with the pair page, below */

#define SG_CELL_W   42          /* an encoder cell; the three sit at 0, 43, 86 */
#define SG_TOP_H    8
#define SG_TOP_RULE 9
#define SG_FOOT_Y   52          /* the rule above the two switch cells */

static const int SG_CELL_X[3] = { 0, 43, 86 };

/* the encoder band: three names, a cell inverted whole when `lit` says so */
static void sg_top(MfxScreen* s, const char* const name[3], const int lit[3])
{
    for (int c = 0; c < 3; ++c) {
        if (lit[c]) ru_rect(&s->cv, SG_CELL_X[c], 0, SG_CELL_W, SG_TOP_H, 1);
        ru_text_c(&s->cv, RU_F4, SG_CELL_X[c] + SG_CELL_W / 2, 1, name[c], !lit[c]);
    }
    ru_rect(&s->cv, SG_CELL_X[1] - 1, 0, 1, SG_TOP_H, 1);
    ru_rect(&s->cv, SG_CELL_X[2] - 1, 0, 1, SG_TOP_H, 1);
    ru_rect(&s->cv, 0, SG_TOP_RULE, MS_W, 1, 1);
}

/* the switch band: two words, as the Dwarf writes its own footers; a cell
   inverted when what it names is on */
static void sg_bottom(MfxScreen* s, const char* left, const char* right, int lit_left, int lit_right)
{
    const char* word[2] = { left, right };
    const int x[2] = { 0, 64 }, w[2] = { 63, 64 }, lit[2] = { lit_left, lit_right };
    ru_rect(&s->cv, 0, SG_FOOT_Y, MS_W, 1, 1);
    ru_rect(&s->cv, 63, SG_FOOT_Y + 1, 1, 11, 1);
    for (int k = 0; k < 2; ++k) {
        char t[12];
        snprintf(t, sizeof t, "%s", word[k]);
        while ((int)strlen(t) * 6 - 1 > w[k] - 2) t[strlen(t) - 1] = '\0';
        if (lit[k]) ru_rect(&s->cv, x[k] + 1, SG_FOOT_Y + 2, w[k] - 1, 10, 1);
        if (t[0]) ru_text(&s->cv, RU_F57, x[k] + (w[k] - ((int)strlen(t) * 6 - 1)) / 2, SG_FOOT_Y + 3, t, !lit[k]);
    }
}

/* a value as a bar: a frame, filled from the left */
static void sg_bar(MfxScreen* s, int x, int y, int w, int h, float frac)
{
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    ru_frame(&s->cv, x, y, w, h, 1);
    int fill = (int)((float)(w - 2) * frac);
    if (fill < 1) fill = 1;
    ru_rect(&s->cv, x + 1, y + 1, fill, h - 2, 1);
}

/* a small framed word */
static void sg_tag(MfxScreen* s, int x, int y, const char* t)
{
    const int w = ru_width(RU_F4, t) + 6;
    ru_frame(&s->cv, x, y, w, 9, 1);
    ru_text(&s->cv, RU_F4, x + 3, y + 2, t, 1);
}

/* A switch kept down: its cell fills from the left as the hold comes due, the
   word under it turning white. */
static void sg_hold_fill(MfxScreen* s, int right, float done)
{
    const int x = right ? 65 : 1, room = right ? 63 : 62;
    if (done <= 0.0f) return;
    if (done > 1.0f) done = 1.0f;
    ru_rect(&s->cv, x, SG_FOOT_Y + 2, ms_round((float)room * done), 10, RU_INVERT);
}

/* ---- the lists (scenes, board, back of an effect): four lines ---- */
#define SG_ROW_Y   11
#define SG_ROW_H   10
#define SG_ROWS     4

/* ---- the page of one effect ---- */
#define SG_VALUE_Y  11
#define SG_BAR_Y    26
#define SG_BAR_H    13
#define SG_BAR_W    36
#define SG_NAME_Y   44

/* bottom left: the looper has cut the effects (CUT), and this one obeys it (LP) */
/* the small words in the corners of an effect's page: the looper's cut, the
   scene last played or saved, whether the effect follows the looper */
static void sg_corner_tags(MfxScreen* s, const Mfx* m, int sl)
{
    int x = 0;
    if (m->cut_active) {
        ru_rect(&s->cv, 0, 44, 15, 7, 1);
        ru_text(&s->cv, RU_F4, 2, 45, "CUT", 0);
        x = 17;
    }
    if (m->scene_cur > 0) {
        const char tag[3] = { 'S', (char)('0' + m->scene_cur), 0 };
        ru_rect(&s->cv, 117, 44, 11, 7, 1);
        ru_text(&s->cv, RU_F4, 119, 45, tag, 0);
    }
    if (ms_follows(m, sl)) sg_tag(s, x, 43, "LP");
}

/* tapping a tempo: the time in big, what to do, and two squares that
   beat it (filled for the first quarter of each beat, still between two taps) */
#define SG_TAP_IDLE_MS   508.0     /* the beat shown when no tempo is set */
#define SG_TAP_SQUARE    8
static const int SG_TAP_X[2] = { 14, 106 };

static void sg_tap(MfxScreen* s, const Mfx* m)
{
    char t[16];
    const double ms_now = (double)m->now * 1000.0 / (double)(m->fs > 0.0f ? m->fs : 48000.0f);
    const double beat = m->dl_time_target_ms > 20.0f ? (double)m->dl_time_target_ms : SG_TAP_IDLE_MS;
    const double into = ms_now - beat * (double)(long)(ms_now / beat);
    const int lit = into < beat * 0.25 && m->tap_count == 0;
    snprintf(t, sizeof t, "%d MS", (int)(m->dl_time_target_ms + 0.5f));
    ru_text_c(&s->cv, RU_FB, 64, 15, t, 1);
    ru_text(&s->cv, RU_F5, 42, 31, m->tap_count ? "TAP AGAIN" : "TAP TEMPO", 1);
    for (int i = 0; i < 2; ++i) {
        if (lit) ru_rect(&s->cv, SG_TAP_X[i], 18, SG_TAP_SQUARE, SG_TAP_SQUARE, 1);
        else     ru_frame(&s->cv, SG_TAP_X[i], 18, SG_TAP_SQUARE, SG_TAP_SQUARE, 1);
    }
}

static void sg_effect(MfxScreen* s, const Mfx* m, int sl)
{
    Knobs3 k;
    ms_knobs_of_slot(m, sl, &k);
    const char* const name[3] = { k.lab[0], k.lab[1], k.lab[2] };
    static const int none[3] = { 0, 0, 0 };
    sg_top(s, name, none);
    if (m->tap_mode && has_tempo(sl)) sg_tap(s, m);
    else for (int e = 0; e < 3; ++e) {
        const int cx = SG_CELL_X[e] + SG_CELL_W / 2;
        ru_text_c(&s->cv, RU_FB, cx, SG_VALUE_Y, k.val[e], 1);
        sg_bar(s, SG_CELL_X[e] + 3, SG_BAR_Y, SG_BAR_W, SG_BAR_H, k.v[e]);
    }
    if (sl == SLOT_AMP) {
        if (!m->amp_on) {
            const int w = ru_width(RU_F5, "BYPASS") + 4;
            ru_rect(&s->cv, 64 - w / 2, 43, w, 9, 1);
            ru_text_c(&s->cv, RU_F5, 64, SG_NAME_Y, "BYPASS", 0);
        } else {
            char t[20];
            snprintf(t, sizeof t, "< %s >", amp_foot_name(m->amp_cur));
            ru_text_c(&s->cv, RU_F5, 64, SG_NAME_Y, t, 1);
        }
    } else {
        ru_text_c(&s->cv, RU_F5, 64, SG_NAME_Y, slot_name(sl), 1);
    }
    sg_corner_tags(s, m, sl);
}

/* What a switch says, from the two words the plugin writes for it on the
   text faces (a name, a state): both when they fit the cell, else the one
   that tells more - the name for a plain ON/OFF, "1 NAME" for "PICK 1" and a
   name, the state otherwise. */
static void sg_face(char out[20], const char* label, const char* value, int room)
{
    char both[40];
    if (!value[0]) { snprintf(out, 20, "%s", label); return; }
    snprintf(both, sizeof both, "%s %s", label, value);
    const int n = (int)strlen(both);
    if (n == 0 || 6 * n - 1 <= room) { snprintf(out, 20, "%s", both); return; }
    if (!strcmp(value, "ON") || !strcmp(value, "OFF")) { snprintf(out, 20, "%s", label); return; }
    const int l = (int)strlen(label);
    if (l > 0 && label[l - 1] >= '0' && label[l - 1] <= '9') {
        snprintf(both, sizeof both, "%c %s", label[l - 1], value);
        const int k = (int)strlen(both);
        if (k == 0 || 6 * k - 1 <= room) { snprintf(out, 20, "%s", both); return; }
    }
    snprintf(out, 20, "%s", value);
}

/* The two feet of the board. Switch 1 tells where it goes next; switch 2 is
   the effect in hand when nothing else is going on, and otherwise what the
   plugin itself writes for it (tuner, tempo, pair, a hold under way). */
static void sg_feet(MfxScreen* s, const Mfx* m)
{
    const Disp *dn = &m->disp[D_NAV], *dv = &m->disp[D_VALIDATE];
    char left[20], right[20];
    int lit_l = 0, lit_r, own = 0;                   /* own: switch 2 shows the effect in hand */
    int page2 = 0;
    if (m->tuner_on) snprintf(left, sizeof left, "NAV EXIT");
    else if (m->pair_state == PAIR_LIVE) {
        sg_face(left, dn->label, dn->value, 61);
        lit_l = dn->led_colour != LV2_HMI_LED_Colour_Off;
        page2 = 0;
    } else {
        if (m->tap_mode || m->amp_pick) snprintf(left, sizeof left, "NAV OK");
        else {
            snprintf(left, sizeof left, ">%.18s", ms_slot_short(m, slot_step(m, m->sel, 1)));
            own = m->pair_state == PAIR_OFF && m->hold_what == HOLD_NONE;
        }
        page2 = m->on_page2 && !s->second && m->pair_state == PAIR_OFF;
    }
    if (page2) {                                     /* the Dwarf is on its second page: there the feet are Tap and Scene */
        char tap[24], scene[24];
        snprintf(tap, sizeof tap, "TAP %d", (int)(m->dl_time_target_ms + 0.5f));
        if (m->scene_cur > 0) snprintf(scene, sizeof scene, "SCENE %d>", m->scene_cur);
        else snprintf(scene, sizeof scene, "SCENE>");
        sg_bottom(s, tap, scene, m->tap_held, 0);
        return;
    }
    if (own) {
        snprintf(right, sizeof right, "%.19s", ms_slot_short(m, m->sel));
        lit_r = slot_on(m, m->sel);
    } else {
        sg_face(right, dv->label, dv->value, 62);
        lit_r = dv->led_colour != LV2_HMI_LED_Colour_Off;
    }
    if (m->nav_held && !m->tuner_on && m->pair_state == PAIR_OFF && !m->nav_consumed) {
        /* switch 1 kept down: "previous" from half a second on, the cell
           filling until the scenes open */
        if (m->nav_stage == 1) { sg_bottom(s, "PREV", right, 0, lit_r); sg_hold_fill(s, 0, m->nav_prog); return; }
        if (m->nav_stage == 2) { sg_bottom(s, "SCENES", right, 1, lit_r); return; }
    }
    sg_bottom(s, left, right, lit_l, lit_r);
}

/* ---- the fine settings of an effect, one line each ----
   A name, the value as a bar when it is a number, the value in figures or in
   words. Used by the back of an effect on the first screen and by the second
   screen. */
#define SG_FINE_NAME_W  50
#define SG_FINE_BAR_X   53
#define SG_FINE_BAR_W   35

static void sg_fine_row(MfxScreen* s, const Mfx* m, int row, const ParamSpec* sp, int here)
{
    const int y = SG_ROW_Y + row * SG_ROW_H;
    const float v = m->pval[sp->port];
    const char* word = value_name(sp->port, v);
    char figures[12];
    if (here) ru_rect(&s->cv, 0, y, SG_FINE_NAME_W, SG_ROW_H, RU_LIT);
    ru_text(&s->cv, RU_F5, 2, y + 1, sp->label, !here);
    if (!word) {
        char f[9];
        p_format(sp, v, f); rtrim(f);
        snprintf(figures, sizeof figures, "%s", f);
        word = figures;
        sg_bar(s, SG_FINE_BAR_X, y + 1, SG_FINE_BAR_W, 7, p_norm(sp, v));
    }
    ru_text(&s->cv, RU_F5, RU_W - ru_width(RU_F5, word), y + 1, word, RU_LIT);
}

/* a line of the chain: in or out of the sound, of the walk, of the looper's cut */
static void sg_chain_row(MfxScreen* s, const Mfx* m, int row, int sl, int line, int here)
{
    static const char* const LINE[3] = { "CHAIN", "CYCLE", "LOOPER" };
    static const char* const STATE[3][2] = { { "OUT", "IN" }, { "HIDDEN", "SHOWN" }, { "FREE", "FOLLOW" } };
    const int y = SG_ROW_Y + row * SG_ROW_H;
    const char* word = STATE[line][ms_line_on(m, sl, line) ? 1 : 0];
    if (here) ru_rect(&s->cv, 0, y, SG_FINE_NAME_W, SG_ROW_H, RU_LIT);
    ru_text(&s->cv, RU_F5, 2, y + 1, LINE[line], !here);
    ru_text(&s->cv, RU_F5, RU_W - ru_width(RU_F5, word), y + 1, word, RU_LIT);
}

/* the long form: more lines than encoders. Encoder 1 walks the lines, 2 sets
   the one in hand, 3 takes the effect in or out of the sound. */
static void sg_back(MfxScreen* s, const Mfx* m)
{
    const int sl = m->sel, nx = extra_count(m), tot = nx + MS_CHAIN_LINES;
    const int sel = back_row_eff(m), live = slot_live(m, sl);
    char head[24];
    snprintf(head, sizeof head, "ROW %d/%d", sel + 1, tot);
    const char* const name[3] = { head, "VALUE", live ? "IN" : "OUT" };
    const int lit[3] = { 0, 0, live };
    sg_top(s, name, lit);

    int top = sel - 1;
    if (top > tot - SG_ROWS) top = tot - SG_ROWS;
    if (top < 0) top = 0;
    for (int r = 0; r < SG_ROWS && top + r < tot; ++r) {
        const int i = top + r;
        if (i < nx) sg_fine_row(s, m, r, extra_at(m, i), i == sel);
        else sg_chain_row(s, m, r, sl, i - nx, i == sel);
    }
}

/* the short form, on the second screen: three settings or fewer, one encoder
   each. The band names them; the one last turned is lit, and its line too. */
static void sg_fine_direct(MfxScreen* s, const Mfx* m)
{
    const int nx = extra_count(m), sel = back_row_eff(m);   /* the line in hand, as the long form counts it: past the settings, none is lit */
    const char* name[3] = { "", "", "" };
    int lit[3] = { 0, 0, 0 };
    for (int i = 0; i < 3; ++i) { if (i < nx) name[i] = extra_at(m, i)->label; lit[i] = (i == sel); }   /* the cell of the line in hand is lit, named or not */
    sg_top(s, name, lit);
    for (int i = 0; i < nx && i < SG_ROWS; ++i) sg_fine_row(s, m, i, extra_at(m, i), i == sel);
}

/* ---- the scenes: four lines, what each holds ---- */

/* ---- the board: every effect and every scene, one line each ----
   Behind the tuner. An effect says whether NAV still passes on it (CYCLE)
   and whether the sound goes through it (CHAIN); a scene, whether it holds
   something and whether it is the one playing. */
#define SG_BOARD_NAME_W   42     /* the name's cell, the only part a selected line inverts */
#define SG_BOARD_LP_X     43
#define SG_BOARD_MID_CX   64
#define SG_BOARD_RIGHT_CX 107

static void sg_board(MfxScreen* s, const Mfx* m)
{
    int list[HUB_N], n = 0, sel = 0;
    for (int k = 0; k < HUB_N; ++k) {
#ifdef MFX_ACOUSTIC
        if (k == FX_FUZZ) continue;
#endif
        if (k == m->cfg_fx) sel = n;
        list[n++] = k;
    }
    const int on_scene = m->cfg_fx >= N_FX + 2;
    char head[24];
    snprintf(head, sizeof head, "ROW %d/%d", sel + 1, n);
    const char* const name[3] = { head, on_scene ? "SAVE" : "CYCLE", on_scene ? "LOAD" : "CHAIN" };
    static const int none[3] = { 0, 0, 0 };
    sg_top(s, name, none);

    int top = sel - 1;
    if (top > n - SG_ROWS) top = n - SG_ROWS;
    if (top < 0) top = 0;
    for (int r = 0; r < SG_ROWS && top + r < n; ++r) {
        const int k = list[top + r], y = SG_ROW_Y + r * SG_ROW_H, here = (top + r == sel);
        const char *label, *mid, *right;
        char scene[24];
        if (k >= N_FX + 2) {
            const int q = k - (N_FX + 2);
            snprintf(scene, sizeof scene, "SCENE %d", q + 1);
            label = scene;
            mid   = scene_stored(m, q) ? "STORED" : "EMPTY";
            right = m->scene_cur == q + 1 ? "PLAYING" : "-";
        } else {
            label = ms_slot_short(m, k);
            mid   = slot_visible(m, k) ? "SHOWN" : "HIDDEN";
            right = slot_live(m, k) ? "IN" : "OUT";
        }
        if (here) ru_rect(&s->cv, 0, y, SG_BOARD_NAME_W, SG_ROW_H, 1);
        ru_text(&s->cv, RU_F5, 2, y + 1, label, !here);
        if (k < N_FX + 2 && ms_follows(m, k)) ru_text(&s->cv, RU_F4, SG_BOARD_LP_X, y + 2, "LP", 1);
        ru_text_c(&s->cv, RU_F4, SG_BOARD_MID_CX, y + 2, mid, 1);
        ru_text_c(&s->cv, RU_F4, SG_BOARD_RIGHT_CX, y + 2, right, 1);
    }
}

/* what a scene switches on, in a few words */
static void sg_scene_words(const Mfx* m, int k, char* out, size_t cap)
{
    const int mask = (int)(m->pval[P_SCENE_MASK0 + k] + 0.5f);
    size_t n = 0;
    out[0] = 0;
    for (int sl = 0; sl <= N_FX + 1; ++sl) {
        const int bit = sl < N_FX ? sl : (sl == SLOT_AMP ? 7 : 8);
        if (!((mask >> bit) & 1)) continue;
        const char* word = sl == SLOT_AMP ? "AMP" : sl == SLOT_REVERB ? "VERB" : slot_name(sl);   /* short: the line is narrow */
        n += (size_t)snprintf(out + n, n < cap ? cap - n : 0, "%s%s", n ? " " : "", word);
        if (n >= cap) break;
    }
    if (!out[0]) snprintf(out, cap, "ALL OFF");
}

static void sg_scenes(MfxScreen* s, const Mfx* m)
{
    char head[24];
    snprintf(head, sizeof head, "SCENE %d/%d", m->scn_row + 1, N_SCENE);
    const char* const name[3] = { head, "SCENES", "NAME" };
    static const int none[3] = { 0, 0, 0 };
    sg_top(s, name, none);
    for (int k = 0; k < N_SCENE && k < SG_ROWS; ++k) {
        const int y = SG_ROW_Y + k * SG_ROW_H, sel = (k == m->scn_row), stored = scene_stored(m, k);
        char num[2] = { (char)('1' + k), 0 };
        if (sel) ru_rect(&s->cv, 0, y, MS_W, SG_ROW_H, 1);
        ru_text(&s->cv, RU_F5, 3, y + 1, num, !sel);
        if (stored) {                                   /* its name, larger, then what it switches on */
            char words[28];
            int x = 13;
            sg_scene_words(m, k, words, sizeof words);
            if (m->scene_name[k][0]) {
                ru_text(&s->cv, RU_F5, x, y + 1, m->scene_name[k], !sel);
                x += ru_width(RU_F5, m->scene_name[k]) + 5;
            }
            ru_text(&s->cv, RU_F4, x, y + 2, words, !sel);
        }
        const char* state = !stored ? "EMPTY" : (m->scene_cur == k + 1 ? "PLAYING" : "");   /* an empty line is empty, whatever was last asked */
        ru_text(&s->cv, RU_F4, 124 - ru_width(RU_F4, state), y + 2, state, !sel);
    }
    /* switch 2 kept down on a scene that exists saves over it: the word
       changes once the hold is under way, and its cell fills */
    const int stored = scene_stored(m, m->scn_row), holding = m->scn_hold > 0.2f;
    const char* right = (holding || !stored) ? "SAVE" : "GO";
    if (!m->nav_held) sg_bottom(s, "NEXT", right, 0, 0);
    else {
        const char* left = m->nav_stage > 1 ? (m->scn_by_press ? "SCENES" : "EXIT")
                         : m->nav_stage == 1 ? "PREV" : "NEXT";
        sg_bottom(s, left, right, m->nav_stage != 1, 0);
        if (m->nav_stage == 1) sg_hold_fill(s, 0, m->nav_prog);
    }
    if (stored && holding) sg_hold_fill(s, 1, (m->scn_hold - 0.2f) / 0.8f);
}

/* the name of a scene, being written: eight places, a dot where nothing is yet */
static void sg_scene_name(MfxScreen* s, const Mfx* m)
{
    char head[24];
    snprintf(head, sizeof head, "NAME S%d", m->scn_row + 1);
    const int on_box = m->scn_cursor >= SCN_AT_OK;         /* there the third encoder presses, it writes nothing */
    const char* const name[3] = { head, "CURSOR", on_box ? "TURN" : "LETTER" };
    static const int lit[3] = { 1, 0, 0 };
    sg_top(s, name, lit);
    for (int i = 0; i < SCENE_NAME_N; ++i) {
        const int x = 19 + 12 * i;
        const char one[2] = { m->scn_draft[i], 0 };
        if (one[0] == ' ' || !one[0]) ru_rect(&s->cv, x + 2, 32, 2, 2, 1);
        else ru_text(&s->cv, RU_FB, x, 20, one, 1);
        if (i == m->scn_cursor) ru_rect(&s->cv, x - 1, 36, 8, 2, 1);
    }
    ru_frame(&s->cv, 23, 40, 28, 10, 1);
    ru_text_c(&s->cv, RU_F5, 37, 41, "OK", 1);
    ru_frame(&s->cv, 61, 40, 44, 10, 1);
    ru_text_c(&s->cv, RU_F5, 83, 41, "CANCEL", 1);
    if (m->scn_cursor == SCN_AT_OK) ru_rect(&s->cv, 24, 41, 26, 8, RU_INVERT);
    if (m->scn_cursor == SCN_AT_CANCEL) ru_rect(&s->cv, 62, 41, 42, 8, RU_INVERT);
    sg_bottom(s, "CANCEL", "OK", 0, 0);
}

/* ---- the pair: two effects, one under each switch ---- */
#include "mfx-icons.h"

static int sg_icon_of(int sl)
{
    switch (sl) {
    case FX_DRIVE:    return ICON_DRIVE;
    case FX_FUZZ:     return ICON_FUZZ;
    case FX_CHORUS:   return ICON_CHORUS;
    case FX_DELAY:    return ICON_DELAY;
#ifdef MFX_ACOUSTIC
    case FX_SOLO:     return ICON_COMP;      /* on the acoustic this slot is the compressor */
#else
    case FX_SOLO:     return ICON_SOLO;
#endif
    case FX_TREM:     return ICON_TREM;
    case FX_OCTAVE:   return ICON_OCTAVE;
    case SLOT_REVERB: return ICON_REVERB;
    }
    return -1;
}

/* An effect's drawing, 41 x 31. The straight parts are shapes (the web page
   redraws them); the curves, arcs and note heads are pixels only, taken from
   the picture in mfx-icons.h. */
static void sg_icon(MfxScreen* s, int icon, int x, int y)
{
    RuCanvas* c = &s->cv;
    if (icon < 0 || icon >= ICON_N) return;
    const uint8_t* b = MFX_ICON[icon];
    for (int r = 0; r < ICON_H; ++r)
        for (int q = 0; q < ICON_W; ++q)
            if (b[r * ICON_STRIDE + (q >> 3)] & (0x80 >> (q & 7))) ru_px(c, x + q, y + r, RU_LIT);
    switch (icon) {
    case ICON_DRIVE:                                 /* a wave, cut flat between two dotted lines */
        ru_rect(c, x, y + 8, ICON_W, 1, RU_DARK);
        ru_dots(c, 0, x, y + 7, ICON_W);
        ru_dots(c, 0, x, y + 23, ICON_W);
        break;
    case ICON_FUZZ:                                  /* a square wave, eight half periods */
        for (int i = 0; i < 8; ++i) {
            ru_rect(c, x + 5 * i, y + (i & 1 ? 25 : 9), 5, 1, RU_LIT);
            if (i < 7) ru_rect(c, x + 5 * (i + 1), y + 9, 1, 17, RU_LIT);
        }
        break;
    case ICON_DELAY:                                 /* five repeats, each shorter */
        for (int i = 0; i < 5; ++i) ru_rect(c, x + 9 * i, y + 5 + 4 * i, 4, 20 - 4 * i, RU_LIT);
        break;
    case ICON_SOLO:                                  /* a level bar, an arrow up, "+DB" */
        ru_frame(c, x + 4, y + 17, 32, 9, RU_LIT);
        ru_rect(c, x + 6, y + 19, 18, 5, RU_LIT);
        ru_rect(c, x + 26, y + 9, 5, 9, RU_LIT);
        for (int d = -5; d <= 5; ++d) {
            const int a = d < 0 ? -d : d;
            ru_rect(c, x + 28 + d, y + 3 + a, 1, 7 - a, RU_LIT);
        }
        ru_text(c, RU_F4, x + 2, y + 3, "+DB", RU_LIT);
        break;
    case ICON_COMP:                                  /* a wave held between two lines, an arrow pressing on each */
        ru_rect(c, x + 4, y + 11, 33, 1, RU_LIT);
        ru_rect(c, x + 4, y + 21, 33, 1, RU_LIT);
        ru_rect(c, x + 20, y + 2, 1, 7, RU_LIT);
        ru_rect(c, x + 20, y + 23, 1, 7, RU_LIT);
        break;
    case ICON_TREM:                                  /* a loudspeaker: its magnet and its edge */
        ru_rect(c, x + 2, y + 11, 5, 9, RU_LIT);
        ru_rect(c, x + 14, y + 4, 1, 23, RU_LIT);
        break;
    case ICON_OCTAVE:                                /* two notes: their stems */
        ru_rect(c, x + 13, y + 1, 1, 10, RU_LIT);
        ru_rect(c, x + 29, y + 13, 1, 10, RU_LIT);
        break;
    default:                                         /* chorus, reverb: curves only */
        break;
    }
}

#define SG_HALF_W   64
#define SG_BODY_Y   10
#define SG_BODY_H   42

/* one half: its drawing and its name, the whole half inverted while the
   effect plays; the name underlined on the side the encoders follow */
static void sg_pair_half(MfxScreen* s, const Mfx* m, int right, int sl, int lit, int followed)
{
    const int cx = right ? 96 : 31;
    sg_icon(s, sg_icon_of(sl), right ? 76 : 11, SG_BODY_Y);
    ru_text_c(&s->cv, RU_F5, cx, 42, ms_slot_short(m, sl), RU_LIT);
    if (lit) ru_rect(&s->cv, right ? SG_HALF_W + 1 : 0, SG_BODY_Y, right ? SG_HALF_W - 1 : SG_HALF_W, SG_BODY_H, RU_INVERT);
    if (followed) ru_rect(&s->cv, cx - 15, 50, 31, 1, RU_INVERT);
}

/* the pair is locked: each foot says its effect and whether it plays */
static void sg_pair_feet(MfxScreen* s, const Mfx* m)
{
    const int on_l = slot_on(m, m->pair_nav), on_r = slot_on(m, m->pair_val);
    char l[20], r[20];
    snprintf(l, sizeof l, "%s %s", ms_slot_short(m, m->pair_nav), on_l ? "ON" : "OFF");
    snprintf(r, sizeof r, "%s %s", ms_slot_short(m, m->pair_val), on_r ? "ON" : "OFF");
    sg_bottom(s, l, r, on_l, on_r);
}

static void sg_pair(MfxScreen* s, const Mfx* m)
{
    const int live = m->pair_state == PAIR_LIVE;
    const int on_l = live && slot_on(m, m->pair_nav), on_r = live && slot_on(m, m->pair_val);
    if (live) {
        /* the encoders are those of the effect last stamped on */
        Knobs3 k;
        ms_knobs_of_slot(m, m->pair_last, &k);
        const char* const name[3] = { k.lab[0], k.lab[1], k.lab[2] };
        static const int none[3] = { 0, 0, 0 };
        sg_top(s, name, none);
    } else {
        static const char* const name[3] = { "PAIR", "CHOOSE", "HOLD:LOCK" };
        static const int lit[3] = { 1, 0, 0 };
        sg_top(s, name, lit);
    }
    ru_rect(&s->cv, SG_HALF_W, SG_BODY_Y, 1, SG_BODY_H, RU_LIT);
    sg_pair_half(s, m, 0, m->pair_nav, on_l, live && m->pair_last == m->pair_nav);
    sg_pair_half(s, m, 1, m->pair_val, on_r, live && m->pair_last == m->pair_val);
    if (live) sg_pair_feet(s, m);
    else sg_bottom(s, "NEXT", "NEXT", 0, 0);
    if (m->pair_hold_nav > 0.05f) sg_hold_fill(s, 0, m->pair_hold_nav);
    if (m->pair_hold_val > 0.05f) sg_hold_fill(s, 1, m->pair_hold_val);
}

#endif

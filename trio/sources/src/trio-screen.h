/* TRIO -- the screen, one full-screen widget ("screen", 128 x 64).

   It depends on NO port: it reads the state of the plugin and draws it.

     y  0- 8  three cells over the three encoders: the setting pointed at,
              its value, the tempo. While encoder 1 turns: SET n/25 | VALUE |
              tempo, and the body becomes the list of settings.
     y  9     rule
     y 11-19  the head of the page: its name on a dark tab, where the loop is,
              and at the right what it does (or the message of the moment)
     y 21-51  the body, each mode its own
     y 52     rule
     y 53-63  two cells over the two switches. The LEFT cell is the switch
              that chooses (hit_r / sw1), the RIGHT cell the switch that plays
              (hit_l / sw2): that is how they sit on the pedal.

   The switch that chooses decides at RELEASE, by how long it was held; while
   it is held its cell says what letting go now would do:
     0.25 s  "PAIR?"   and the cell fills            -> the long action at 1.5 s
     1.5 s   "LET GO: PAIR" above, "SEQ?" and the cell fills again
     3 s     "SEQ" lit                               -> the next mode
     5 s     nothing

   The words of the switches come from sw_texts(), the same as the labels
   sent to the firmware: the drawn screen and the text screen cannot disagree.

   Drawn with the shared kit (remy-ui.h, stage-kit.h, stage-fonts.h), the
   instruments from trio-icons.h. Included from trio.c AFTER Trio, sw_texts(),
   nav_value(), lm(), src_pat(), item_name() and STYLES. No libm, no
   allocation, bounded loops.

   Sending: the picture wanted is compared with the one the device has, and
   only what changed goes, in bands of 8 rows narrowed to byte columns. A
   token bucket bounds the flow; the first picture of a showing is due. */

#ifndef TRIO_SCREEN_H
#define TRIO_SCREEN_H
#include <stdio.h>
#include "trio-screen-types.h"
#include "stage-kit.h"
#include "trio-icons.h"

#define TS_HEAD_Y    11         /* the head of the page: nine rows from here */
#define TS_BODY_Y    21
#define TS_BODY_END  51

/* a word cut to the room it has */
static void ts_fit(char* out, size_t cap, int font, const char* word, int room)
{
    snprintf(out, cap, "%s", word ? word : "");
    while (out[0] && ru_width(font, out) > room) out[strlen(out) - 1] = '\0';
}

static unsigned ts_bpm(const Trio* t)
{
    return t->tempo < 40.0f ? 40u : (t->tempo > 200.0f ? 200u : (unsigned)(t->tempo + 0.5f));
}
static int ts_spbar(const Trio* t) { return t->spbar > 0 ? t->spbar : 16; }

/* ------------------------------------------------------------- the feet --- */

/* what the choosing switch does when let go after 1.5 s */
static const char* ts_long_word(const Trio* t)
{
    if (t->mode == M_PERCU) return t->sub == SUB_SELECT ? "LOCK" : (t->sub == SUB_PAIRE ? "CHOOSE" : "PAIR");
    if (t->mode == M_SEQ) return t->sub == SUB_TRANSPORT ? "EDIT" : "TRANSP";
    if (t->sub != SUB_MAIN) return "STYLES";
    return (t->mode == M_FAV && fav_first(t, -1) < 0) ? "NONE" : "PAIR";
}
static int ts_next_mode(const Trio* t)
{
    return ((t->pend_mode >= 0 ? t->pend_mode : t->mode) + 1) & 3;
}

/* the word of a switch: "LABEL VALUE" when both fit the cell, else the label */
static void ts_foot_word(char* out, size_t cap, int has, const char* label, const char* value, int room)
{
    out[0] = 0;
    if (!has) return;
    snprintf(out, cap, "%s", label[0] ? label : value);
    if (label[0] && value[0] && ru_width(RU_F57, label) + 6 + ru_width(RU_F57, value) <= room)
        snprintf(out, cap, "%s %s", label, value);
}

static void ts_feet(RuCanvas* c, const TrioScreen* s, const Trio* t)
{
    SwTexts o;
    char play[40], choose[40], ask[16], go[24];
    const int lit_play = s->fl_l > 0.0;

    sw_texts(t, &o);
    ts_foot_word(play, sizeof play, o.has_l, o.ll, o.lv, 61);
    ts_foot_word(choose, sizeof choose, o.has_r, o.rl, o.rv, 62);

    switch (t->r_stage) {
    case RS_SHORT:                      /* held a little: the long action is coming */
        snprintf(ask, sizeof ask, "%s?", ts_long_word(t));
        sk_bottom(c, ask, play, 0, lit_play);
        sk_hold_fill(c, 0, t->r_fill);
        break;
    case RS_LONG:                       /* let go now: the long action; hold on: the next mode */
        snprintf(ask, sizeof ask, "%s?", NAV_MODES[ts_next_mode(t)]);
        snprintf(go, sizeof go, "LET GO: %s", ts_long_word(t));
        ru_rect(c, 0, 42, RU_W, 10, RU_DARK);
        ru_rect(c, 0, 41, RU_W, 1, RU_LIT);
        ru_text_c(c, RU_F5, 64, 43, go, RU_LIT);
        sk_bottom(c, ask, play, 0, lit_play);
        sk_hold_fill(c, 0, t->r_fill);
        break;
    case RS_MODE:                       /* let go now: the next mode */
        sk_bottom(c, NAV_MODES[ts_next_mode(t)], play, 1, lit_play);
        break;
    default:
        sk_bottom(c, choose, play, s->fl_r > 0.0, lit_play);
        break;
    }
}

/* -------------------------------------------------------------- the top --- */

static void ts_tempo_cell(const Trio* t, char* out, size_t cap)
{
    if (t->sync_src) snprintf(out, cap, "SYNC %u", ts_bpm(t));
    else if (t->tempo_set) snprintf(out, cap, "%u BPM", ts_bpm(t));
    else snprintf(out, cap, "NO TEMPO");
}
static void ts_top(RuCanvas* c, const char* a, const char* b, const char* d)
{
    const char* const name[3] = { a, b, d };
    static const int lit[3] = { 0, 0, 0 };
    sk_top(c, name, lit);
}

/* ------------------------------------------------------------- the head --- */

static const char* ts_page_tag(const Trio* t)
{
    if (t->sub == SUB_SELECT) return "SELECT";
    if (t->sub == SUB_PAIRE) return "PAIR";
    if (t->mode == M_SEQ) return t->sub == SUB_TRANSPORT ? "TRANSPORT" : "SEQ";
    return NAV_MODES[t->mode & 3];
}

/* the name of the page on a dark tab, `right` against the right edge (lit:
   on a tab too), `mid` in the middle of what is left - or not at all when
   it would touch either */
static void ts_head(RuCanvas* c, const Trio* t, const char* mid, const char* right, int lit)
{
    const char* tag = ts_page_tag(t);
    const int left = ru_width(RU_F5, tag) + 6;
    int edge = RU_W;
    ru_rect(c, 0, TS_HEAD_Y, left - 2, 9, RU_LIT);
    ru_text(c, RU_F5, 2, TS_HEAD_Y + 1, tag, RU_DARK);
    if (right[0]) {
        const int w = ru_width(RU_F5, right);
        if (lit) ru_rect(c, RU_W - (w + 4), TS_HEAD_Y, w + 4, 9, RU_LIT);
        ru_text(c, RU_F5, (lit ? RU_W - 2 : RU_W) - w, TS_HEAD_Y + 1, right, !lit);
        edge = 122 - w;
    }
    if (mid[0]) {
        const int half = ru_width(RU_F5, mid) / 2, cx = (left + edge) / 2;
        if (left < cx - half && cx + half < edge) ru_text(c, RU_F5, cx - half, TS_HEAD_Y + 1, mid, RU_LIT);
    }
}

/* ------------------------------------------------------------- the grid --- */

static int ts_hit(const Trio* t, int snd, int st)
{
    if (st < 0) return 0;
    if (lm(t) == M_RYTHME) {
        if (snd >= NSND) return 0;
        return (STYLES[t->style].pat[st % STEPS_PER_BAR] >> snd) & 1u;
    }
    return st < t->total_steps && src_pat(t)[snd][st] != 0;
}

/* the lanes shown: the rule of the web page (gui_out), so that both show
   the same lines in the same order */
static int ts_lanes(const Trio* t, int* lanes, int max)
{
    int n = 0, i, k;
    if (lm(t) == M_RYTHME) {
        uint16_t used = 0;
        for (k = 0; k < STEPS_PER_BAR; k++) used |= STYLES[t->style].pat[k];
        for (i = 0; i < NSND && n < max; i++)
            if (used & (uint16_t)(1u << i)) lanes[n++] = i;
    } else {
        const PatRow* P = src_pat(t);
        if (lm(t) == M_SEQ) lanes[n++] = t->inst_l;      /* the sound of the foot first */
        for (i = 0; i < NSND && n < max; i++) {
            if (lm(t) == M_SEQ && i == t->inst_l) continue;
            for (k = 0; k < t->total_steps; k++) if (P[i][k]) { lanes[n++] = i; break; }
        }
    }
    return n;
}

/* four letters for a sound, in front of its lane */
static void ts_short4(char* d, size_t cap, const char* name)
{
    static const char* const map[][2] = {
        { "KICK AC", "KCAC" }, { "STOMP", "STMP" }, { "SNARE", "SNAR" }, { "SIDESTK", "SIDE" },
        { "FINGERS", "FING" }, { "TAMB 2", "TMB2" }, { "MARACA", "MARA" }, { "HATLOFI", "HLOF" },
        { "COWBELL", "COWB" }, { "CRASH", "CRSH" }
    };
    size_t i;
    for (i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (strcmp(name, map[i][0]) == 0) { snprintf(d, cap, "%s", map[i][1]); return; }
    snprintf(d, cap, "%.4s", name);
}

/* One bar in squares: the name of the sound in front, a square a step,
   empty = an outline, a hit = full, the steps grouped by beat, the figure of
   each beat under its first step. The play head: the whole column of the
   step being played, inverted, from above the first lane down to the rule
   of the feet. */
#define TS_NAMEW 19
static void ts_grid(RuCanvas* c, const Trio* t, int y0, int maxl, int mark_first)
{
    int lanes[6], nl, l, k, b;
    const int spbar = ts_spbar(t);
    const int spb = t->spb > 0 ? t->spb : 4;
    const int cs = t->cur_step;
    const int bar = (cs < 0 ? 0 : cs) / spbar;
    int vis = spbar, win0 = 0, nbeats, gap, sq, row, ph = -1;
    int xs[48];

    if (maxl > 6) maxl = 6;
    nl = ts_lanes(t, lanes, maxl);
    if (nl == 0 && lm(t) == M_SEQ) { lanes[0] = t->inst_l; nl = 1; }
    while (vis > 16) vis = (vis + 1) / 2;          /* 6/4, 12/4: the grid slides */
    if (vis < spbar) {
        const int in_bar = (cs < 0 ? 0 : cs) - bar * spbar;
        win0 = (in_bar / vis) * vis;
    }
    nbeats = (vis + spb - 1) / spb;
    gap = spb > 3 ? 2 : 1;
    /* the largest square that fits the width, and the lanes there are the height */
    {
        const int between = (nbeats - 1) * gap, room = 48 - y0, n1 = nl > 0 ? nl : 1;
        if (vis * 6 + between <= 108 && n1 * 8 <= room) sq = 5;
        else if (vis * 5 + between <= 108 && n1 * 7 <= room) sq = 4;
        else sq = 3;
        row = sq + 3;
        {
            const int x0 = TS_NAMEW + 1 + (109 - (vis * (sq + 1) + between)) / 2;
            for (k = 0; k < vis && k < 48; k++) xs[k] = x0 + k * (sq + 1) + ((win0 + k) / spb - win0 / spb) * gap;
        }
    }
    if (t->running && cs >= 0) {
        const int k2 = cs - bar * spbar - win0;
        if (k2 >= 0 && k2 < vis) ph = k2;
    }

    for (l = 0; l < nl; l++) {
        char nm[8];
        const int y = y0 + l * row;
        const int snd = lanes[l];
        ts_short4(nm, sizeof nm, snd_of(snd)->name);
        if (mark_first && l == 0) {                    /* the sound of the foot, on a dark tab */
            ru_rect(c, 0, y - 1, TS_NAMEW - 1, sq + 2, RU_LIT);
            ru_text(c, RU_F4, 1, y + (sq - 6) / 2, nm, RU_DARK);
        } else ru_text(c, RU_F4, 1, y + (sq - 6) / 2, nm, RU_LIT);
        for (k = 0; k < vis; k++) {
            const int st = bar * spbar + win0 + k;
            if (win0 + k >= spbar) break;
            if (ts_hit(t, snd, st)) ru_rect(c, xs[k], y, sq, sq, RU_LIT);
            else ru_frame(c, xs[k], y, sq, sq, RU_LIT);
        }
    }
    /* the figures of the beats */
    {
        const int yr = y0 + nl * row;
        for (b = 0; b < nbeats; b++) {
            const int k0 = b * spb - (win0 % spb);
            char d[8];
            if (k0 < 0 || k0 >= vis) continue;
            snprintf(d, sizeof d, "%d", win0 / spb + b + 1);
            ru_text(c, RU_F4, xs[k0], yr, d, RU_LIT);
        }
    }
    /* the play head, over everything it crosses */
    if (ph >= 0) ru_rect(c, xs[ph] - 1, y0 - 2, sq + 2, SK_FOOT_Y - (y0 - 2), RU_INVERT);
}

/* ----------------------------------------------------------- the bodies --- */

static void ts_icon(RuCanvas* c, int snd, int cx, int cy)
{
    const uint8_t* g;
    if (snd < 0 || snd >= 16) return;
    g = TRIO_ICON[snd];
    for (int y = 0; y < TI_H; y++)
        for (int x = 0; x < TI_W; x++)
            if (g[y * TI_ROWB + (x >> 3)] & (0x80u >> (x & 7))) ru_px(c, cx - TI_W / 2 + x, cy - TI_H / 2 + y, RU_LIT);
}
static const char* ts_snd_name(int snd) { return snd >= 0 && snd < NSND ? KIT[snd].name : "?"; }

/* the loop that goes on under the hits: its name and how far it is */
static void ts_loop_line(RuCanvas* c, const Trio* t)
{
    const char* nm = lm(t) == M_RYTHME ? STYLES[t->style].name
                   : lm(t) == M_FAV ? FAV_NAMES[t->fav_cur < 0 ? 0 : t->fav_cur] : "SEQ";
    const int total = t->total_steps > 0 ? t->total_steps : ts_spbar(t);
    const float f = (float)(t->step_pos / (double)total);
    char b[10];
    int n = 1;
    ts_fit(b, sizeof b, RU_F4, nm, 30);
    ru_text(c, RU_F4, 48, 45, b, RU_LIT);
    ru_frame(c, 80, 45, 48, 6, RU_LIT);
    if (f > 1.0f) n = 46;
    else if (f >= 0.0f) { n = (int)(f * 46.0f); if (n < 1) n = 1; }
    ru_rect(c, 81, 46, n, 4, RU_LIT);
}

/* PERCU. One sound: its drawing, its name large, the next one under it.
   A pair (chosen, or being chosen): the two drawings side by side, each
   over its switch. */
static void ts_body_percu(RuCanvas* c, const TrioScreen* s, const Trio* t)
{
    char b[24], nx[24];
    if (t->sub == SUB_PAIRE || t->sub == SUB_SELECT) {
        const int snd[2] = { t->inst_r, t->inst_l };
        const int lit[2] = { t->sub == SUB_PAIRE && s->fl_r > 0.0, t->sub == SUB_PAIRE && s->fl_l > 0.0 };
        ru_rect(c, 64, 11, 1, 40, RU_LIT);
        for (int k = 0; k < 2; k++) {
            const int x0 = k ? 65 : 0, cx = k ? 96 : 31;
            ts_fit(b, 12, RU_F4, ts_snd_name(snd[k]), 60);
            ts_icon(c, snd[k], cx, 27);
            ru_text_c(c, RU_F4, cx, 44, b, RU_LIT);
            if (lit[k]) ru_rect(c, x0, 10, 64, 42, RU_INVERT);
        }
        return;
    }
    ts_fit(b, 16, RU_FB, ts_snd_name(t->inst_l), 80);
    ts_icon(c, t->inst_l, 22, 36);
    ru_text_c(c, RU_FB, 87, 23, b, RU_LIT);
    snprintf(nx, sizeof nx, ">%s", ts_snd_name(next_active(t, t->inst_l)));
    ru_text_c(c, RU_F4, 87, 37, nx, RU_LIT);
    if (t->inst_mute[t->inst_l]) ru_text(c, RU_F4, 46, 45, "MUTED", RU_LIT);
    if (s->fl_l > 0.0) ru_rect(c, 0, 21, 45, 31, RU_INVERT);
    if (t->running) ts_loop_line(c, t);
}

/* choosing a style or a favourite: the one pointed at large, its neighbours above and under */
static void ts_body_list(RuCanvas* c, const Trio* t)
{
    const int nmax = t->mode == M_FAV ? NFAV : NSTYLES;
    int item[3], j;
    char b[16];
    item[1] = t->sel_val;
    item[2] = item_next(t, item[1]);
    item[0] = item[1];
    for (j = 0; j < nmax; j++)
        if (item_ok(t, j) && item_next(t, j) == item[1] && j != item[1]) { item[0] = j; break; }
    for (j = 0; j < 3; j++) {
        item_name(t, item[j], b);
        if (j == 1) {
            ru_rect(c, 0, 30, RU_W, 14, RU_LIT);
            ru_text_c(c, RU_FB, 64, 31, b, RU_DARK);
        } else if (item[j] != item[1]) ru_text_c(c, RU_F5, 64, j ? 45 : 21, b, RU_LIT);
    }
}

/* two styles or two favourites, one a switch: the one that plays is lit */
static void ts_body_pair(RuCanvas* c, const Trio* t)
{
    const int item[2] = { *pair_a((Trio*)t), *pair_b((Trio*)t) };
    for (int k = 0; k < 2; k++) {
        const int on = t->running && item_cur(t) == item[k];
        const int x = k ? 65 : 0;
        char b[16];
        item_name(t, item[k], b);
        if (on) ru_rect(c, x, 21, 63, 9, RU_LIT); else ru_frame(c, x, 21, 63, 9, RU_LIT);
        ru_text_c(c, RU_F4, x + 31, 22, b, !on);
    }
    ts_grid(c, t, 33, 2, 0);
}

/* the settings, four at a time: encoder 1 walks them, encoder 2 sets the one pointed at */
static void ts_settings(RuCanvas* c, const Trio* t)
{
    char head[16], bpm[16], nm[12], val[24], v[20];
    int first = t->nav_sel - 1, i;
    snprintf(head, sizeof head, "SET %d/%d", t->nav_sel + 1, NAV_N);
    ts_tempo_cell(t, bpm, sizeof bpm);
    ts_top(c, head, "VALUE", bpm);
    if (first < 0) first = 0;
    if (first > NAV_N - 4) first = NAV_N - 4;
    for (i = 0; i < 4; i++) {
        const int k = first + i, y = SK_ROW_Y + i * SK_ROW_H;
        nav_value(t, k, val);
        ts_fit(nm, sizeof nm, RU_F5, NAV[k].shortn, 47);
        ts_fit(v, sizeof v, RU_F5, val, 90);
        sk_line(c, y, nm, v, k == t->nav_sel);
    }
}

/* -------------------------------------------------------------- the page --- */

static void ts_page(RuCanvas* c, const TrioScreen* s, const Trio* t)
{
    char val[24], bpm[16], mid[16], right[16];
    const int spbar = ts_spbar(t);
    const int cs = t->cur_step < 0 ? 0 : t->cur_step;
    int lit = 0;

    nav_value(t, t->nav_sel, val);
    ts_tempo_cell(t, bpm, sizeof bpm);
    ts_top(c, NAV[t->nav_sel].name, val, bpm);

    /* the middle: where the loop is, or what is being chosen */
    mid[0] = 0;
    if (t->sub == SUB_SELECT) {
        if (t->mode == M_PERCU) snprintf(mid, sizeof mid, "CHOOSE");
        else if (t->mode == M_FAV) snprintf(mid, sizeof mid, t->sel_stage ? "FAV B" : "FAV A");
        else snprintf(mid, sizeof mid, t->sel_stage ? "STYLE 2" : "STYLE 1");
    } else if (t->mode != M_PERCU) {
        int bars = t->total_steps / spbar;
        if (bars < 1) bars = 1;
        if (t->running || t->tempo_set) snprintf(mid, sizeof mid, "BAR %d/%d", cs / spbar + 1, bars);
        else snprintf(mid, sizeof mid, "%d BARS", bars);
    }

    /* the right: the message of the moment, else what the loop does */
    right[0] = 0;
    if (t->msg_t > 0.0 && t->msg) { snprintf(right, sizeof right, "%s", t->msg); lit = 1; }
    else if (t->pend_mode >= 0 && t->pend_mode != t->mode) {
        static const char* const THEN[4] = { "PERCU", "SEQ", "RHYTHM", "FAV" };
        snprintf(right, sizeof right, "THEN %s", THEN[t->pend_mode & 3]);
    } else if (t->running) {
        if (is_player(t)) item_name(t, item_cur(t), right);
        else snprintf(right, sizeof right, "BEAT %d", (cs % spbar) / (t->spb > 0 ? t->spb : 4) + 1);
    } else if (t->arm_at > 0.0 || t->countin > 0) snprintf(right, sizeof right, "COUNT-IN");
    else if (is_player(t)) item_name(t, item_cur(t), right);
    else if (t->mode == M_SEQ) snprintf(right, sizeof right, t->learn == 1 ? "HIT AGAIN" : "READY");
    else if (t->spb > 0) snprintf(right, sizeof right, "%d/%d", t->spbar / t->spb, t->spb == 2 ? 8 : 4);
    else snprintf(right, sizeof right, "%d/%d", t->spbar / 4, 4);

    if (t->mode == M_PERCU && (t->sub == SUB_PAIRE || t->sub == SUB_SELECT)) {
        /* the two drawings take the whole height; only a message comes over them */
        ts_body_percu(c, s, t);
        if (lit) {
            ru_rect(c, 0, 10, RU_W, 11, RU_DARK);
            ts_head(c, t, mid, right, 1);
        }
        return;
    }
    ts_head(c, t, mid, right, lit);
    if (t->sub == SUB_SELECT) ts_body_list(c, t);
    else if (t->mode == M_PERCU) ts_body_percu(c, s, t);
    else if (t->mode == M_SEQ) ts_grid(c, t, 23, 3, t->sub != SUB_TRANSPORT);
    else if (t->sub == SUB_PAIRE) ts_body_pair(c, t);
    else if (t->mode == M_FAV && !item_ok(t, t->fav_cur)) {
        ru_text(c, RU_F5, 37, 25, "NO FAVORITE", RU_LIT);
        ru_text(c, RU_F4, 31, 37, "SAVE ONE FROM SEQ", RU_LIT);
    } else ts_grid(c, t, 23, 3, 0);
}

/* the name of the page, on its tab over the picture (see TsTag) */
static void ts_tag(RuCanvas* c, TrioScreen* s)
{
    TsTag* g = &s->tag;
    if (__atomic_exchange_n(&g->fresh, 0, __ATOMIC_ACQ_REL)) g->t = TS_NAME_S;
    if (!g->show || !g->name[0]) g->t = 0.0;
    if (g->kept) {
        if (g->stride == TS_STRIDE && g->rows == TS_TAG_H)
            for (int r = 0; r < TS_TAG_H; r++)
                if (!memcmp(s->cur + r * TS_STRIDE, g->over + r * TS_STRIDE, TS_STRIDE))
                    memcpy(s->cur + r * TS_STRIDE, g->under + r * TS_STRIDE, TS_STRIDE);
        g->kept = 0;
    }
    if (!(g->t > 0.0)) return;
    memcpy(g->under, s->cur, TS_TAG_H * TS_STRIDE);
    sk_name_tag(c, g->name);
    memcpy(g->over, s->cur, TS_TAG_H * TS_STRIDE);
    g->kept = 1; g->stride = TS_STRIDE; g->rows = TS_TAG_H;
    g->t -= s->age;
}

static void ts_render(TrioScreen* s, const Trio* t)
{
    RuCanvas c;
    ru_begin(&c, s->cur, NULL);
    if (t->nav_show > 0.0) ts_settings(&c, t); else ts_page(&c, s, t);
    ts_feet(&c, s, t);
    ts_tag(&c, s);
}

/* -------------------------------------------------------------- sending --- */

/* the byte columns of a band that differ from what the device has; 0 when none */
static int ts_band_span(const TrioScreen* s, int band, int* c0, int* c1, int* y1)
{
    const int y0 = band * 8;
    int bw = ((int)s->w + 7) / 8;
    *y1 = y0 + 8; *c0 = TS_STRIDE; *c1 = -1;
    if (*y1 > (int)s->h) *y1 = (int)s->h;
    if (bw > TS_STRIDE) bw = TS_STRIDE;
    for (int y = y0; y < *y1; y++)
        for (int c = 0; c < bw; c++)
            if (s->cur[y * TS_STRIDE + c] != s->dev[y * TS_STRIDE + c]) {
                if (c < *c0) *c0 = c;
                if (c > *c1) *c1 = c;
            }
    return *c1 >= 0;
}

/* The bands of 8 rows that changed, each narrowed to byte columns, paid in
   tokens. A picture goes whole or waits: sent band by band as the tokens
   came, a change shows as a wipe down the screen, the top of the new page
   over the bottom of the old one. So the price of everything that changed
   is worked out first, and when it cannot be paid yet nothing goes - unless
   it is more than the bucket ever holds, and then waiting would be for
   ever: that one goes in bands, and the band that could not be paid is the
   one the next turn starts with. */
static void ts_flush(TrioScreen* s, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)s->h + 7) / 8;
    uint8_t buf[8 * TS_STRIDE];
    if (nb > TS_H / 8) nb = TS_H / 8;

    if (!mandatory) {
        double total = 0.0;
        for (int band = 0; band < nb; band++) {
            int c0, c1, y1;
            if (ts_band_span(s, band, &c0, &c1, &y1)) total += (double)((c1 - c0 + 1) * (y1 - band * 8));
        }
        if (s->tokens < total && total <= TS_BUCKET) { s->skipped++; return; }
    }

    for (int i = 0; i < nb; i++) {
        int band = (s->band0 + i) % nb;
        int y0 = band * 8, y1, c0, c1;
        int bw = ((int)s->w + 7) / 8, stride, cost, width;
        if (bw > TS_STRIDE) bw = TS_STRIDE;
        if (!ts_band_span(s, band, &c0, &c1, &y1) && !mandatory) continue;
        if (mandatory) { c0 = 0; c1 = bw - 1; }    /* content unknown: everything, without comparing */
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (double)cost > s->tokens) {
            s->band0 = band;                       /* due: resume here */
            s->skipped++;
            return;
        }
        s->tokens -= (double)cost;
        if (s->tokens < 0.0) s->tokens = 0.0;
        for (int y = y0; y < y1; y++)
            memcpy(buf + (y - y0) * stride, s->cur + y * TS_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)s->w) width = (int)s->w - c0 * 8;
        s->draw->draw_bitmap(s->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0,
                             (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (int y = y0; y < y1; y++)
            memcpy(s->dev + y * TS_STRIDE + c0, s->cur + y * TS_STRIDE + c0, (size_t)stride);
        s->sends++;
        s->bytes += (uint32_t)cost;
    }
    s->band0 = 0;
}

static int ts_visible(const TrioScreen* s)
{
    return s->draw && __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE) != NULL;
}

/* From run(), every block, after update_screen() (which runs the timers of
   the messages). A new handle = a new showing: everything is to be drawn
   again, and it is HERE that we learn it, not in widget_shown(), so that the
   picture and its copy are only ever touched by run(). */
static void ts_tick(TrioScreen* s, const Trio* t, double dt)
{
    ALABS_HMI_Widget wh;
    if (!s->draw) return;
    wh = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (!wh) { s->last = NULL; return; }
    if (wh != s->last) {
        s->last = wh;
        s->w = s->pw; s->h = s->ph;
        memset(s->dev, 0, TS_BYTES);        /* worthless: the first picture goes whole */
        s->virgin = 1;
        s->band0 = 0;
        s->hl_prev = t->hits_l; s->hr_prev = t->hits_r;
        __atomic_store_n(&s->tag.fresh, 1, __ATOMIC_RELEASE);   /* the page appears: its name comes up */
    }
    s->age += dt;

    /* the cells light with the press counts of the feet */
    if (t->hits_l != s->hl_prev) { s->hl_prev = t->hits_l; s->fl_l = TS_FLASH_S; }
    if (t->hits_r != s->hr_prev) { s->hr_prev = t->hits_r; s->fl_r = TS_FLASH_S; }
    if (s->fl_l > 0.0) s->fl_l -= dt;
    if (s->fl_r > 0.0) s->fl_r -= dt;
    s->clock += dt;

    s->tokens += dt * TS_RATE_BPS;
    if (s->tokens > TS_BUCKET) s->tokens = TS_BUCKET;
    s->since += dt;
    if (s->since < TS_PERIOD_S && !s->virgin) return;
    s->since = 0.0;

    ts_render(s, t);
    s->frames++;
    s->age = 0.0;
    ts_flush(s, wh, s->virgin);         /* the first picture is due */
    s->virgin = 0;
}

/* The name of the page as the web page left it: sixteen ports, a character
   each (capitals; the fonts have no small letters). When it changes the tab
   comes up - if pn_show asks for it. From run(), before ts_tick(). */
static void ts_name_ports(TrioScreen* s, const Trio* t)
{
    char nm[TS_NAME_N + 1];
    const char* p = nm;
    int n = 0;
    for (; n < TS_NAME_N; n++) {
        int c;
        if (!t->ctl[P_PN1_0 + n]) break;
        c = (int)(*t->ctl[P_PN1_0 + n] + 0.5f);
        if (c >= 'a' && c <= 'z') c -= 32;
        else if (c < 32 || c > 95) break;
        nm[n] = (char)c;
    }
    while (n > 0 && nm[n - 1] == ' ') n--;
    nm[n] = 0;
    while (*p == ' ') p++;
    if (strcmp(s->tag.name, p)) {
        memcpy(s->tag.name, p, strlen(p) + 1);
        if (s->tag.name[0]) s->tag.fresh = 1;
    }
    s->tag.show = t->ctl[P_PN_SHOW] && *t->ctl[P_PN_SHOW] > 0.5f;
}

/* ------------------------------------------------------------- the host --- */

/* not real time: the handle is published LAST */
static void ts_shown(TrioScreen* s, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area)
{
    uint16_t w = TS_W, h = TS_H;
    if (!wh) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) {
        w = area->width; h = area->height;
    }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > TS_W) w = TS_W;
    if (h > TS_H) h = TS_H;
    s->pw = w; s->ph = h;
    __atomic_store_n(&s->handle, wh, __ATOMIC_RELEASE);
}

static void ts_hidden(TrioScreen* s, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&s->handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
}

#endif /* TRIO_SCREEN_H */

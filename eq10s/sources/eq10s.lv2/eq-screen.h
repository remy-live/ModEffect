/* EQ10S -- the whole display (widget "screen", 128 x 64), to the common charter: the three encoder cells
 * on top, the two switches at the bottom, drawn with the shared kit (remy-ui.h, stage-kit.h).
 *
 *   a band      BAND n | GAIN | WIDTH     its frequency, gain and width in large type; the ten bands as
 *                                          bars on the 0 dB line (hollow when the EQ is off), the one in
 *                                          hand in a frame
 *   a page      VOLUME, PRESET, MEMORY or LINK | VALUE | RENAME (on MEMORY)
 *   memories    MEM n/8 | MEMORIES         four names at a time, the one in hand lit, PLAYING on the one
 *                                          that plays; switch 1 NEXT (longer: PREV), switch 2 GO
 *   renaming    NAME n | CURSOR | LETTER   the eight letters, then OK and CANCEL
 *
 * Switch 1 kept down shows what letting go would do: STORE filling, then MEMS.
 * The picture is drawn into the Curve widget's buffer and leaves through cw_flush(): it is the same
 * widget machinery, showing the other symbol. Included by plugin.c after readings(). */
#ifndef EQ10_SCREEN_H
#define EQ10_SCREEN_H
#include "stage-kit.h"

#define ES_ZERO_Y   38          /* the 0 dB line */
#define ES_BAR_W     9
#define ES_READ_Y   11          /* the large readings */
#define ES_NAME_S    1.0        /* the page's name stays up this long */
#define ES_TAG_H    12

static int es_band_x(int b) { return 3 + 12 * b + b / 3; }

static void es_top(RuCanvas* c, const char* a, const char* b, const char* d, int lit_first)
{
    const char* const name[3] = { a, b, d };
    const int lit[3] = { lit_first, 0, 0 };
    sk_top(c, name, lit);
}

/* the ten bands on the 0 dB line: a bar a dB a pixel, filled when the EQ is on, hollow when it is off */
static void es_bars(RuCanvas* c, const Eq* s)
{
    for (int x = 0; x < RU_W; x += 2) ru_px(c, x, ES_ZERO_Y, RU_LIT);
    for (int b = 0; b < N_BANDS; ++b) {
        const float v = s->live[s->in_sel].gain_db[b];
        const int x = es_band_x(b);
        int g = (int)(v + (v >= 0.f ? 0.5f : -0.5f));
        if (g < -12) g = -12;
        if (g > 12) g = 12;
        if (s->bypass && g != 0) {
            if (g > 0) ru_frame(c, x, ES_ZERO_Y - g, ES_BAR_W, g + 1, RU_LIT);
            else ru_frame(c, x, ES_ZERO_Y, ES_BAR_W, 1 - g, RU_LIT);
        } else if (g > 0) ru_rect(c, x, ES_ZERO_Y - g, ES_BAR_W, g + 1, RU_LIT);
        else if (g < 0) ru_rect(c, x, ES_ZERO_Y, ES_BAR_W, 1 - g, RU_LIT);
        else ru_rect(c, x, ES_ZERO_Y, ES_BAR_W, 1, RU_LIT);
        if (s->pos == b) ru_frame(c, x - 2, 25, 13, 26, RU_LIT);
    }
}

/* the switches. Switch 1 kept down says what letting go would do. */
static void es_feet(RuCanvas* c, const Eq* s, const char* left, const char* right, int lit_right)
{
    if (s->hold_stage == 2 || (s->mems && s->mems_held)) sk_bottom(c, "MEMS", right, 1, lit_right);
    else if (s->hold_stage == 1) {
        sk_bottom(c, s->mems ? "PREV" : "STORE", right, 0, lit_right);
        sk_hold_fill(c, 0, s->hold_fill);
    } else sk_bottom(c, left, right, 0, lit_right);
}

/* The edition without feet: where the two switch cells were, what they used to say - the input the knobs
   edit, the memory that plays (starred when the curve has left it), the EQ on or off (lit when OFF: that
   is the one to notice). */
static void es_status(RuCanvas* c, const Eq* s, const char* in)
{
    char nm[16], mem[24];
    mem_name(s, s->mem, nm, sizeof nm);
    snprintf(mem, sizeof mem, "%s%s", nm, mem_dirty(s) ? "*" : "");
    while (mem[0] && ru_width(RU_F5, mem) > 56) mem[strlen(mem) - 1] = '\0';
    sk_status(c, in, mem, s->bypass ? "EQ OFF" : "EQ ON", s->bypass);      /* OFF is the one to notice */
}

/* ------------------------------------------------------------------ LEARN --- */

/* one band's bar on the 0 dB line, v pixels tall (11 at most): filled, or only its outline */
static void es_bar(RuCanvas* c, int x, int w, float v, int filled)
{
    int g = (int)(v + (v >= 0.f ? 0.5f : -0.5f));
    if (g < -11) g = -11;
    if (g > 11) g = 11;
    if (g == 0) { ru_rect(c, x, ES_ZERO_Y, w, 1, RU_LIT); return; }
    if (filled) { if (g > 0) ru_rect(c, x, ES_ZERO_Y - g, w, g + 1, RU_LIT); else ru_rect(c, x, ES_ZERO_Y, w, 1 - g, RU_LIT); }
    else        { if (g > 0) ru_frame(c, x, ES_ZERO_Y - g, w, g + 1, RU_LIT); else ru_frame(c, x, ES_ZERO_Y, w, 1 - g, RU_LIT); }
}

/* The LEARN stop, in its three states.
     waiting     LEARN | TARGET | START     the target's shape: where each band should sit (half scale)
     listening   LISTEN | IN n | STOP       what is heard against the target, band by band and as it comes:
                                            a bar up is too much of that band, a bar down too little;
                                            the line under them fills in thirty seconds of sound
     comparing   COMPARE | HEAR | KEEP      the curve that is HEARD as full bars, its name lit; the other
                                            one as a dash across each band, where its bar would end. Turning
                                            encoder 2 makes the bars jump from one to the other. What is
                                            drawn is each curve's SHAPE, around its own average: the proposal
                                            is shifted as a whole to be as loud as the other (eq-learn.h), and
                                            drawn as it is that shift would hide what it changes. Two pixels
                                            a dB when both shapes fit within 5.5 dB, one otherwise. */
static void es_learn(RuCanvas* c, const Eq* s)
{
    const Learn* l = &s->learn;
    char lt[24], md[24], rt[24], in[16];
    const char* third = page_third(s);
    readings(s, lt, md, rt, sizeof lt);
    snprintf(in, sizeof in, "IN %d", (l->stage == LEARN_IDLE ? s->in_sel : l->in) + 1);

    if (l->stage == LEARN_LISTEN) es_top(c, "LISTEN", in, third, 1);
    else if (l->stage == LEARN_COMPARE) es_top(c, "COMPARE", "HEAR", third, 1);
    else es_top(c, "LEARN", "TARGET", third[0] == '-' ? "" : third, 1);

    for (int x = 0; x < RU_W; x += 2) ru_px(c, x, ES_ZERO_Y, RU_LIT);
    if (l->stage == LEARN_COMPARE) {
        const int w_b = ru_width(RU_FB, "BEFORE"), w_a = ru_width(RU_FB, "AFTER");
        if (!l->side) ru_rect(c, 1, ES_READ_Y - 1, w_b + 4, 14, RU_LIT); else ru_rect(c, RU_W - w_a - 5, ES_READ_Y - 1, w_a + 4, 14, RU_LIT);
        ru_text(c, RU_FB, 3, ES_READ_Y, "BEFORE", l->side ? RU_LIT : RU_DARK);
        ru_text(c, RU_FB, RU_W - w_a - 3, ES_READ_Y, "AFTER", l->side ? RU_DARK : RU_LIT);
        if (md[0]) ru_text_c(c, RU_F5, 64, ES_READ_Y + 3, md, RU_LIT);
        {
            const Curve* heard = l->side ? &l->after : &l->before;
            const Curve* other = l->side ? &l->before : &l->after;
            float top = 0.f, px, mh = 0.f, mo = 0.f;
            int n = 0;
            for (int b = 0; b < N_BANDS; ++b) if (s->usable[b]) { mh += heard->gain_db[b]; mo += other->gain_db[b]; ++n; }
            if (n) { mh /= (float)n; mo /= (float)n; }
            for (int b = 0; b < N_BANDS; ++b) {
                if (absf(heard->gain_db[b] - mh) > top) top = absf(heard->gain_db[b] - mh);
                if (absf(other->gain_db[b] - mo) > top) top = absf(other->gain_db[b] - mo);
            }
            px = top <= 5.5f ? 2.f : 1.f;
            for (int b = 0; b < N_BANDS; ++b) {
                const int x = es_band_x(b);
                float o = (other->gain_db[b] - mo) * px;
                int oy;
                if (!s->usable[b]) continue;
                es_bar(c, x, ES_BAR_W, (heard->gain_db[b] - mh) * px, 1);
                o = o > 11.f ? 11.f : o < -11.f ? -11.f : o;
                oy = ES_ZERO_Y - (int)(o + (o >= 0.f ? 0.5f : -0.5f));
                for (int k = -2; k < ES_BAR_W + 2; ++k) if ((k + 2) % 2 == 0 || k < 0 || k >= ES_BAR_W) ru_px(c, x + k, oy, RU_INVERT);
            }
        }
    } else {
        const char* const txt[3] = { lt, md, rt };
        for (int k = 0; k < 3; ++k) {
            char t[13];
            snprintf(t, sizeof t, "%s", txt[k]);
            while (t[0] && ru_width(RU_FB, t) > SK_CELL_W) t[strlen(t) - 1] = '\0';
            if (t[0]) ru_text_c(c, RU_FB, SK_CELL_X[k] + SK_CELL_W / 2, ES_READ_Y, t, RU_LIT);
        }
        if (l->stage == LEARN_LISTEN) {
            const float* aim = learn_aim(s, l->target, l->in);
            float dev[N_BANDS];
            if (aim) learn_deviation(l, aim, dev);
            for (int b = 0; b < N_BANDS; ++b) {
                if (l->level[b] <= LEARN_NONE) continue;                    /* nothing heard there yet */
                es_bar(c, es_band_x(b), ES_BAR_W, aim ? dev[b] : (l->level[b] + 12.f) * 0.5f, 1);
            }
            ru_frame(c, 0, 49, RU_W, 3, RU_LIT);                            /* thirty seconds of sound */
            ru_rect(c, 0, 49, (int)((float)RU_W * (float)(l->heard_s / LEARN_S)), 3, RU_LIT);
        } else {
            const float* aim = learn_aim(s, l->target, s->in_sel);
            if (aim) {                                                      /* the target's shape, half scale, the strongest band at +6 */
                float top = LEARN_NONE;
                for (int b = 0; b < N_BANDS; ++b) if (aim[b] > top) top = aim[b];
                for (int b = 0; b < N_BANDS; ++b)
                    if (aim[b] > LEARN_NONE) es_bar(c, es_band_x(b), ES_BAR_W, (aim[b] - top) * 0.5f + 6.f, 0);
            } else if (l->target == TGT_SET) ru_text_c(c, RU_F5, 64, 41, "PLAY THE SOUND YOU LIKE", RU_LIT);
            else ru_text_c(c, RU_F5, 64, 41, "NO REF YET: SET REF", RU_LIT);
        }
    }
    snprintf(in, sizeof in, "IN %d", (l->stage == LEARN_IDLE ? s->in_sel : l->in) + 1);
    if (EQ_FEET) es_feet(c, s, in, s->bypass ? "EQ OFF" : "EQ ON", !s->bypass);
    else es_status(c, s, in);
}

static void es_main(RuCanvas* c, const Eq* s)
{
    static const char* const page[POS_ALL - N_BANDS] = { "VOLUME", "PRESET", "MEMORY", "LINK", "LEARN", "INPUT", "EQ", "STORE" };
    char l[24], m[24], r[24], in[16];
    const char* const txt[3] = { l, m, r };
    readings(s, l, m, r, sizeof l);
    if (s->pos < N_BANDS) {
        char band[20];
        snprintf(band, sizeof band, "BAND %d", s->pos + 1);
        es_top(c, band, "GAIN", "WIDTH", 0);
    } else {
        const char* third = page_third(s);
        es_top(c, page[s->pos - N_BANDS], s->pos == POS_STORE ? "WHERE" : "VALUE", third[0] == '-' ? "" : third, 1);
    }
    for (int k = 0; k < 3; ++k) {
        char t[13];
        snprintf(t, sizeof t, "%s", txt[k]);
        while (t[0] && ru_width(RU_FB, t) > SK_CELL_W) t[strlen(t) - 1] = '\0';     /* cut to its cell, never over the next */
        if (t[0]) ru_text_c(c, RU_FB, SK_CELL_X[k] + SK_CELL_W / 2, ES_READ_Y, t, RU_LIT);
    }
    es_bars(c, s);
    snprintf(in, sizeof in, "IN %d", s->in_sel + 1);
    if (EQ_FEET) es_feet(c, s, in, s->bypass ? "EQ OFF" : "EQ ON", !s->bypass);
    else es_status(c, s, in);
}

static void es_mems(RuCanvas* c, const Eq* s)
{
    char head[24];
    int first = s->mems_idx - 1;
    if (first < 0) first = 0;
    if (first > N_MEM - 4) first = N_MEM - 4;
    snprintf(head, sizeof head, "MEM %d/%d", s->mems_idx + 1, N_MEM);
    es_top(c, head, "MEMORIES", "", 0);
    for (int i = 0; i < 4; ++i) {
        const int m = first + i, y = SK_ROW_Y + i * SK_ROW_H, here = m == s->mems_idx;
        char num[12], nm[16];
        snprintf(num, sizeof num, "%d", m + 1);
        mem_name(s, m, nm, sizeof nm);
        if (here) ru_rect(c, 0, y, RU_W, SK_ROW_H, RU_LIT);
        ru_text(c, RU_F5, 3, y + 1, num, here ? RU_DARK : RU_LIT);
        ru_text(c, RU_F5, 18, y + 1, nm, here ? RU_DARK : RU_LIT);
        if (m == s->mem && !mem_dirty(s)) ru_text(c, RU_F4, 124 - ru_width(RU_F4, "PLAYING"), y + 2, "PLAYING", here ? RU_DARK : RU_LIT);
    }
    es_feet(c, s, "NEXT", "GO", 0);
}

static void es_edit(RuCanvas* c, const Eq* s)
{
    char head[24];
    snprintf(head, sizeof head, "NAME %d", s->mem + 1);
    es_top(c, head, "CURSOR", s->cursor < NAME_LEN ? "LETTER" : "TURN", 1);
    for (int i = 0; i < NAME_LEN; ++i) {
        const int x = 16 + 12 * i;
        char ch[2] = { s->edit_name[i], 0 };
        if (ch[0] >= 'a' && ch[0] <= 'z') ch[0] -= 32;
        if (ch[0] && ch[0] != ' ') ru_text(c, RU_FB, x + 3, 20, ch, RU_LIT);
        else ru_rect(c, x + 5, 32, 2, 2, RU_LIT);
        if (i == s->cursor) ru_rect(c, x + 2, 36, 8, 2, RU_LIT);
    }
    {
        const int ok = s->cursor == CURSOR_OK, no = s->cursor == CURSOR_CANCEL;
        if (ok) ru_rect(c, 23, 40, 28, 10, RU_LIT); else ru_frame(c, 23, 40, 28, 10, RU_LIT);
        ru_text_c(c, RU_F5, 37, 41, "OK", ok ? RU_DARK : RU_LIT);
        if (no) ru_rect(c, 61, 40, 44, 10, RU_LIT); else ru_frame(c, 61, 40, 44, 10, RU_LIT);
        ru_text_c(c, RU_F5, 83, 41, "CANCEL", no ? RU_DARK : RU_LIT);
    }
    if (EQ_FEET) sk_bottom(c, "OK", "CANCEL", 0, 0);
    else { ru_rect(c, 0, SK_FOOT_Y, RU_W, 1, RU_LIT); ru_text_c(c, RU_F5, 64, 55, "ON OK OR CANCEL: TURN 3", RU_LIT); }
}

/* The page's name, on a tab hung from the top for a second when it changes or the page appears. The rows
   it covers are kept aside and put back when it goes, unless the picture under it has changed meanwhile. */
static void es_tag(RuCanvas* c, Eq* s)
{
    EqTag* g = &s->tag;
    uint8_t* fb = s->cw.cur;
    double age = s->ms - g->last_ms;
    if (g->last_ms <= 0.0 || g->last_ms > s->ms) age = 0.0;
    g->last_ms = s->ms;
    if (__atomic_exchange_n(&g->fresh, 0, __ATOMIC_ACQ_REL)) g->t = ES_NAME_S;
    if (!g->show || !g->name[0]) g->t = 0.0;
    if (g->kept) {
        for (int r = 0; r < ES_TAG_H; r++)
            if (!memcmp(fb + r * RU_STRIDE, g->over + r * RU_STRIDE, RU_STRIDE))
                memcpy(fb + r * RU_STRIDE, g->under + r * RU_STRIDE, RU_STRIDE);
        g->kept = 0;
    }
    if (!(g->t > 0.0)) return;
    memcpy(g->under, fb, ES_TAG_H * RU_STRIDE);
    sk_name_tag(c, g->name);
    memcpy(g->over, fb, ES_TAG_H * RU_STRIDE);
    g->kept = 1;
    g->t -= age * 0.001;
}

static void es_render(Eq* s)
{
    RuCanvas c;
    ru_begin(&c, s->cw.cur, NULL);
    if (s->editing) es_edit(&c, s);
    else if (s->mems) es_mems(&c, s);
    else if (s->pos == POS_LEARN) es_learn(&c, s);
    else es_main(&c, s);
    es_tag(&c, s);
}

/* the page's name as the web page left it: sixteen ports, one character each (capitals; the fonts have no
   lower case). When it changes the tab comes up - if pn_show asks for it. */
static void es_name_ports(Eq* s)
{
    char nm[17];
    const char* p = nm;
    int n = 0;
    for (; n < 16; n++) {
        const float* q = s->p[PORT_PN1_0 + n];
        int ch = q ? (int)(*q + 0.5f) : 0;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        else if (ch < 32 || ch > 95) break;
        nm[n] = (char)ch;
    }
    while (n > 0 && nm[n - 1] == ' ') n--;
    nm[n] = 0;
    while (*p == ' ') p++;
    if (strcmp(s->tag.name, p)) {
        memcpy(s->tag.name, p, strlen(p) + 1);
        if (s->tag.name[0]) s->tag.fresh = 1;
    }
    s->tag.show = s->p[PORT_PN_SHOW] && *s->p[PORT_PN_SHOW] > 0.5f;
}

#endif /* EQ10_SCREEN_H */

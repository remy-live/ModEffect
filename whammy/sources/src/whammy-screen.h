/* Stage Whammy -- the drawn screen (128 x 64), on the board's kit (stage-kit.h).
 *
 *      -1 OCT  |  ^UP / vDOWN  |  +1 OCT        the three encoders: walk the fields; go time or octave; back time
 *      ------------------------------------
 *      the DOWN bend   | the  |   the UP bend    each bend as its shape in time: go, hold, back;
 *       go ms  back ms | bend |  go ms  back ms  dotted = the side Wham Universal bends to
 *      ------------------------------------
 *            v         |          ^              the two feet, lit while they bend
 *
 * Included after the Whammy structure; its types are in whammy-screen-types.h.
 */
#ifndef WHAMMY_SCREEN_H
#define WHAMMY_SCREEN_H
#include <stdio.h>
#include "stage-kit.h"

/* the fields encoder 1 walks, left to right on the screen */
enum { WF_DOWN_OCT = 0, WF_DOWN_TIMES, WF_UP_TIMES, WF_UP_OCT };

/* ------------------------------------------------------------- the picture --- */

#define WS_DOWN_X0    2         /* the DOWN bend: from its rest line (top) down */
#define WS_DOWN_X1    50
#define WS_DOWN_REST  13
#define WS_UP_X0      78        /* the UP bend: from its rest line (bottom) up */
#define WS_UP_X1      126
#define WS_UP_REST    36
#define WS_SLOPES     38        /* columns the two slopes share; the hold keeps the other ten */
#define WS_GAUGE_MID  31
#define WS_GAUGE_HALF 17

/* one pixel in a sparse grey: every second one on a row in four, every fourth one two rows lower */
static int ws_grey(int x, int y)
{
    static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    return bayer[y & 3][x & 3] <= 2;
}

/* columns of the go slope: its share of the 38, never under 8 nor over 30 */
static int ws_go_columns(int go_ms, int back_ms)
{
    const int sum = go_ms + back_ms;
    int a;
    if (sum <= 0) return WS_SLOPES / 2;
    a = (go_ms * WS_SLOPES + sum / 2) / sum;
    return a > 30 ? 30 : a < 8 ? 8 : a;
}

/* A bend as its shape in time, between columns x0 and x1: from the rest line to `far` in `a` columns,
   ten columns held, then back. `grey` fills it. The outline is one pixel a column, joined to the
   column before; filled, it is two pixels thick on the inside. */
static void ws_shape(RuCanvas* c, int x0, int x1, int rest, int far, int a, int grey)
{
    const int xa = x0 + a, xb = xa + 10, in = far > rest ? -1 : 1;   /* `in`: from the outline toward the rest line */
    int before = rest;
    for (int x = x0; x <= x1; ++x) {
        int y, lo, hi;
        if (x <= xa)      y = rest + (x - x0) * (far - rest) / a;
        else if (x <= xb) y = far;
        else              y = far + (x - xb) * (rest - far) / (x1 - xb);
        lo = y < rest ? y : rest; hi = y < rest ? rest : y;
        if (grey) {
            for (int r = lo; r <= hi; ++r)
                if (r == y || r == y + in || ws_grey(x, r)) ru_px(c, x, r, RU_LIT);
        } else ru_px(c, x, y, RU_LIT);
        if (x != x0) {
            const int from = y < before ? y : before, to = y < before ? before : y;
            for (int r = from; r <= to; ++r) ru_px(c, x, r, RU_LIT);
        }
        before = y;
    }
    for (int x = x0; x <= x1; ++x) ru_px(c, x, rest, RU_LIT);
}

/* a time under its bend, centred on cx but kept between `left` and `right`; in a pill when it is in hand */
static void ws_time(RuCanvas* c, int cx, int left, int right, int ms, int in_hand)
{
    char t[8];
    int wd, half, x;
    snprintf(t, sizeof t, "%d", ms > 9999 ? 9999 : ms < 0 ? 0 : ms);
    wd = ru_width(RU_F5, t); half = wd / 2;
    if (cx <= left + half) cx = left + half + 1;
    if (cx >= right - half) cx = right - 1 - half;
    x = cx - half;
    if (in_hand) {
        const int x0 = x - 3, w = wd + 6;          /* a box with its corners rounded on a radius of 3 */
        for (int r = 40; r <= 48; ++r) {
            const int dy = (r < 43 ? 43 - r : 0) + (r > 45 ? r - 45 : 0);
            for (int k = x0; k < x0 + w; ++k) {
                const int dx = (k < x0 + 3 ? x0 + 3 - k : 0) + (k > x0 + w - 4 ? k - (x0 + w - 4) : 0);
                if (dx * dx + dy * dy <= 9) ru_px(c, k, r, RU_LIT);
            }
        }
        ru_text(c, RU_F5, x, 41, t, RU_DARK);
    } else {
        ru_rect(c, x - 2, 40, wd + 4, 8, RU_DARK);
        ru_text(c, RU_F5, x, 41, t, RU_LIT);
    }
}

/* a small arrowhead three rows high, its point at (x, y) */
static void ws_head(RuCanvas* c, int x, int y, int up, int ink)
{
    for (int k = 0; k < 3; ++k) ru_rect(c, x - k, up ? y + k : y - k, 2 * k + 1, 1, ink);
}

/* a foot's arrow, six rows high */
static void ws_foot(RuCanvas* c, int cx, int up, int ink)
{
    for (int k = 0; k < 6; ++k) {
        const int half = up ? k : 5 - k;
        ru_rect(c, cx - half, 56 + k, 2 * half + 1, 1, ink);
    }
}

static void ws_tick(RuCanvas* c, int y)
{
    ru_rect(c, 53, y, 2, 1, RU_LIT);
    ru_rect(c, 73, y, 2, 1, RU_LIT);
}

static void ws_picture(RuCanvas* c, const Whammy* w)
{
    const int field = w->scr_field;
    const int oct_hi = w->range_hi_semis > 12.5f ? 2 : 1, oct_lo = w->range_lo_semis > 12.5f ? 2 : 1;
    const int go_hi = (int)(w->eff_rise_hi + 0.5f), back_hi = (int)(w->eff_fall_hi + 0.5f);
    const int go_lo = (int)(w->eff_rise_lo + 0.5f), back_lo = (int)(w->eff_fall_lo + 0.5f);
    const int side_in_hand = field == WF_DOWN_TIMES || field == WF_UP_TIMES;
    const float range = w->range_semis >= 1.0f ? w->range_semis : 12.0f;
    float bend = w->semis_cur / range;
    char left[12], right[12];
    const char* name[3] = { left, "", right };
    const int lit[3] = { field == WF_DOWN_OCT, side_in_hand, field == WF_UP_OCT };
    int foot_down = 0, foot_up = 0, a, rows;

    /* the top: the two octaves, and between them the side Wham Universal bends to */
    snprintf(left, sizeof left, "-%d OCT", oct_lo);
    snprintf(right, sizeof right, "+%d OCT", oct_hi);
    sk_top(c, name, lit);
    if (field <= WF_DOWN_TIMES) { ws_head(c, 56, 4, 0, !side_in_hand); ru_text(c, RU_F4, 60, 1, "DOWN", !side_in_hand); }
    else                        { ws_head(c, 60, 2, 1, !side_in_hand); ru_text(c, RU_F4, 64, 1, "UP", !side_in_hand); }

    /* the two bends and their times */
    a = ws_go_columns(go_lo, back_lo);
    ws_shape(c, WS_DOWN_X0, WS_DOWN_X1, WS_DOWN_REST, oct_lo == 2 ? 35 : 24, a, field <= WF_DOWN_TIMES);
    ws_time(c, go_lo + back_lo > 0 ? (a + 4) / 2 : 11, 4, 48, go_lo, field == WF_DOWN_TIMES);
    ws_time(c, go_lo + back_lo > 0 ? (a + 62) / 2 : 40, 4, 48, back_lo, field == WF_DOWN_TIMES);
    a = ws_go_columns(go_hi, back_hi);
    ws_shape(c, WS_UP_X0, WS_UP_X1, WS_UP_REST, oct_hi == 2 ? 14 : 25, a, field >= WF_UP_TIMES);
    ws_time(c, go_hi + back_hi > 0 ? (a + 156) / 2 : 87, 80, 124, go_hi, field == WF_UP_TIMES);
    ws_time(c, go_hi + back_hi > 0 ? (a + 214) / 2 : 116, 80, 124, back_hi, field == WF_UP_TIMES);

    /* the bend itself: a block growing from the middle of the gauge; a mark at one octave when the side has two */
    ru_frame(c, 56, 11, 16, 40, RU_LIT);
    ws_tick(c, WS_GAUGE_MID);
    ru_dots(c, 0, 58, WS_GAUGE_MID, 11);
    if (oct_hi == 2) ws_tick(c, WS_GAUGE_MID - 8);
    if (oct_lo == 2) ws_tick(c, WS_GAUGE_MID + 8);
    if (bend < -1.0f) bend = -1.0f;
    if (bend > 1.0f) bend = 1.0f;
    rows = (int)(bend * (float)WS_GAUGE_HALF + (bend >= 0.0f ? 0.5f : -0.5f));
    if (rows > 0) ru_rect(c, 58, WS_GAUGE_MID - rows, 12, rows + 1, RU_LIT);
    if (rows < 0) ru_rect(c, 58, WS_GAUGE_MID, 12, 1 - rows, RU_LIT);

    /* the feet: the one bending is lit (Wham Universal lights the side it bends to) */
    if (w->active_btn >= 0) {
        const float dir = btn_dir[w->active_btn];
        if (dir != 0.0f ? dir < 0.0f : w->sel_low) foot_down = 1; else foot_up = 1;
    }
    sk_bottom(c, "", "", foot_down, foot_up);
    ws_foot(c, 31, 0, !foot_down);
    ws_foot(c, 96, 1, !foot_up);
}

/* ----------------------------------------------------------------- the tab --- */

static void ws_tag(RuCanvas* c, WhammyScreen* f)
{
    WsTag* g = &f->tag;
    if (__atomic_exchange_n(&g->fresh, 0, __ATOMIC_ACQ_REL)) g->t = WS_NAME_S;
    if (!g->show || !g->name[0]) g->t = 0.0;
    if (g->kept) {
        if (g->stride == WS_STRIDE && g->rows == WS_TAG_H)
            for (int r = 0; r < WS_TAG_H; r++)
                if (!memcmp(f->cur + r * WS_STRIDE, g->over + r * WS_STRIDE, WS_STRIDE))
                    memcpy(f->cur + r * WS_STRIDE, g->under + r * WS_STRIDE, WS_STRIDE);
        g->kept = 0;
    }
    if (!(g->t > 0.0)) return;
    memcpy(g->under, f->cur, WS_TAG_H * WS_STRIDE);
    sk_name_tag(c, g->name);
    memcpy(g->over, f->cur, WS_TAG_H * WS_STRIDE);
    g->kept = 1; g->stride = WS_STRIDE; g->rows = WS_TAG_H;
    g->t -= f->age;
}

static void ws_render(WhammyScreen* f, const Whammy* w)
{
    RuCanvas c;
    ru_begin(&c, f->cur, NULL);
    ws_picture(&c, w);
    ws_tag(&c, f);
}

/* --------------------------------------------------------------- the sending --- */

static int ws_band_span(const WhammyScreen* f, int band, int* c0, int* c1, int* y1)
{
    const int y0 = band * 8;
    int bw = ((int)f->w + 7) / 8;
    *y1 = y0 + 8; *c0 = WS_STRIDE; *c1 = -1;
    if (*y1 > (int)f->h) *y1 = (int)f->h;
    if (bw > WS_STRIDE) bw = WS_STRIDE;
    for (int y = y0; y < *y1; y++)
        for (int c = 0; c < bw; c++)
            if (f->cur[y * WS_STRIDE + c] != f->dev[y * WS_STRIDE + c]) {
                if (c < *c0) *c0 = c;
                if (c > *c1) *c1 = c;
            }
    return *c1 >= 0;
}

/* The bands of 8 rows that changed, cut down to the byte columns touched, paid in tokens. A band that
   cannot be paid waits, and the next turn starts from it. (The later pages of the board price the whole
   picture first and send all of it or nothing; this one is build 20's rule, kept as it is on the Dwarf.
   The gauge is two bytes wide: on the bench the bucket was never short, and both rules sent the same.) */
static void ws_flush(WhammyScreen* f, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)f->h + 7) / 8;
    uint8_t buf[8 * WS_STRIDE];
    if (nb > WS_H / 8) nb = WS_H / 8;
    for (int i = 0; i < nb; i++) {
        int band = (f->band0 + i) % nb;
        int y0 = band * 8, y1, c0, c1;
        int bw = ((int)f->w + 7) / 8, stride, cost, width;
        if (bw > WS_STRIDE) bw = WS_STRIDE;
        if (!ws_band_span(f, band, &c0, &c1, &y1) && !mandatory) continue;
        if (mandatory) { c0 = 0; c1 = bw - 1; }
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (double)cost > f->tokens) { f->band0 = band; f->skipped++; return; }
        f->tokens -= (double)cost;
        if (f->tokens < 0.0) f->tokens = 0.0;
        for (int y = y0; y < y1; y++) memcpy(buf + (y - y0) * stride, f->cur + y * WS_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)f->w) width = (int)f->w - c0 * 8;
        f->draw->draw_bitmap(f->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0, (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (int y = y0; y < y1; y++) memcpy(f->dev + y * WS_STRIDE + c0, f->cur + y * WS_STRIDE + c0, (size_t)stride);
        f->sends++;
        f->bytes += (uint32_t)cost;
    }
    f->band0 = 0;
}

/* From run(), every block. A new handle is a new showing: everything is to be drawn again, and it is
   HERE that it is learnt, not in widget_shown(), so that the picture and its copy are touched by run() only. */
static void ws_tick_screen(WhammyScreen* f, const Whammy* w, double dt)
{
    ALABS_HMI_Widget wh;
    if (!f->draw) return;
    wh = __atomic_load_n(&f->handle, __ATOMIC_ACQUIRE);
    if (!wh) { f->last = NULL; return; }
    if (wh != f->last) {
        f->last = wh;
        f->w = f->pw; f->h = f->ph;
        memset(f->dev, 0, WS_BYTES);
        f->virgin = 1;
        f->band0 = 0;
        __atomic_store_n(&f->tag.fresh, 1, __ATOMIC_RELEASE);
    }
    f->age += dt;
    f->tokens += dt * WS_RATE_BPS;
    if (f->tokens > WS_BUCKET) f->tokens = WS_BUCKET;
    f->since += dt;
    if (f->since < WS_PERIOD_S && !f->virgin) return;
    f->since = 0.0;
    ws_render(f, w);
    f->frames++;
    f->age = 0.0;
    ws_flush(f, wh, f->virgin);
    f->virgin = 0;
}

/* The page's name as the web page left it: sixteen ports, a character each (capitals; the fonts have
   no small letters). When it changes the tab comes up - if pn_show asks for it. */
static void ws_name_ports(WhammyScreen* f, const Whammy* w)
{
    char nm[WS_NAME_N + 1];
    const char* p = nm;
    int n = 0;
    for (; n < WS_NAME_N; n++) {
        int ch = (int)(*w->port[P_PN1_0 + n] + 0.5f);
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        else if (ch < 32 || ch > 95) break;
        nm[n] = (char)ch;
    }
    while (n > 0 && nm[n - 1] == ' ') n--;
    nm[n] = 0;
    while (*p == ' ') p++;
    if (strcmp(f->tag.name, p)) {
        memcpy(f->tag.name, p, strlen(p) + 1);
        if (f->tag.name[0]) f->tag.fresh = 1;
    }
    f->tag.show = *w->port[P_PN_SHOW] > 0.5f;
}

/* not real time: the handle is published LAST */
static void ws_shown(WhammyScreen* f, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area)
{
    uint16_t w = WS_W, h = WS_H;
    if (!wh) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) { w = area->width; h = area->height; }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > WS_W) w = WS_W;
    if (h > WS_H) h = WS_H;
    f->pw = w; f->ph = h;
    __atomic_store_n(&f->handle, wh, __ATOMIC_RELEASE);
}

static void ws_hidden(WhammyScreen* f, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&f->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&f->handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
}

#endif /* WHAMMY_SCREEN_H */

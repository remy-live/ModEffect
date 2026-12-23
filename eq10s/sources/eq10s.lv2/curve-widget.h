/*
  eq10 -- the curve widget.

  Draws the ten band response on an area of the Dwarf display through the
  aLabs HMI widgets extension. Three columns wide: a third of a curve says
  nothing, so the widget asks for the whole content band.

  Included from plugin.c AFTER the maths helpers and the Biquad: it uses
  sincos_pos(), clampf(), absf(), Biquad, band_freq[] and N_BANDS, and adds
  no library of its own. No libm, like the rest of the plugin.

  Nothing here touches the audio path. cw_tick() is called from run() once
  per display period and may call draw_bitmap(), which the host guarantees
  never waits on the display.
*/

#ifndef EQ10_CURVE_WIDGET_H
#define EQ10_CURVE_WIDGET_H

#include "alabs-hmi-widgets.h"

#define CW_SYMBOL      "curve"
#define CW_SYMBOL_FULL "screen"   /* BUILD28: the whole display, to the common charter */
#define CW_COLUMNS  3

#define CW_MAXW     128
#define CW_MAXH      64
#define CW_STRIDE   ((CW_MAXW + 7) / 8)
#define CW_BYTES    (CW_MAXH * CW_STRIDE)

/* The vertical scale. Twelve decibels either side is the plugin's own range,
   so the curve uses the whole height and never clips before the parameter
   does. */
#define CW_DB_SPAN  12.0f

/* The 0 dB reference, drawn sparsely: at every other pixel it is impossible
   to tell from a curve sitting on it, which is exactly where a flat band
   lands. */
#define CW_DOT0     3

/* where the middle field of the header starts (the gain) */
#define CW_MID_X    50

/* The frequency axis: ten octaves from 20 Hz, which puts 31.25 Hz a little in
   from the left edge and 16 kHz a little in from the right. */
#define CW_F0       20.0f
#define CW_OCTAVES  10.0f

/* How often the picture may be sent, and how much of the screen budget a send
   costs. The host does not meter widget traffic yet (it says so), and the
   labels, values and indicators of this same plugin go down the same serial
   line, so the widget draws from the SAME token bucket as the text. That is
   the shared budget, enforced here until the host enforces it for everyone. */
#define CW_PERIOD_MS   50.0     /* 20 pictures a second at most */
#define CW_BYTES_TOKEN 256      /* a token buys this many bytes of bitmap */
#define CW_WHOLE_MAX   1024     /* a picture up to this many bytes is never sent in pieces */

/* ----------------------------------------------------------------- state -- */

typedef struct {
    /* Published by widget_shown() on a non real-time thread and read by
       run(): both go through __atomic_*, the rest of the fields below are
       only ever touched once the handle has been read as non-NULL. */
    ALABS_HMI_Widget handle;

    int      full;               /* the whole display (widget "screen"), not the three-column curve */
    uint16_t w, h;
    int      curve_y;            /* first row of the curve */
    int      curve_h;            /* rows the curve itself gets */
    int      mid;                /* the 0 dB row */
    int      text_y;             /* top row of the header, -1 when no room */

    uint8_t  cur[CW_BYTES];      /* the picture as it should be */
    uint8_t  dev[CW_BYTES];      /* the picture the device has */
    int      virgin;             /* device content unknown: send everything */

    double   next_ms;
    uint32_t sends;              /* bitmaps that actually went out */

    /* the frequency axis, built once per area size */
    int      axis_w;
    float    cs1[CW_MAXW], sn1[CW_MAXW], cs2[CW_MAXW], sn2[CW_MAXW];
    int      bandx[N_BANDS];
} CurveW;

/* ------------------------------------------------------------ small maths -- */

/* 2^x for x >= 0, any size: the integer part goes straight into the exponent
   and only the fraction needs a polynomial. */
static float cw_exp2(float x)
{
    int i = (int)x;
    float t = x - (float)i;                        /* 0 <= t < 1 */
    /* quartic fit of 2^t on [0,1], max error 1.3e-5 */
    float p = ((((0.01367062f * t + 0.05170781f) * t + 0.24187564f) * t
                + 0.69276692f) * t + 0.99995982f);
    union { float f; uint32_t u; } s;
    if (i > 100) i = 100;
    s.u = (uint32_t)(127 + i) << 23;               /* 2^i */
    return p * s.f;
}

/* log2 for x > 0: the exponent comes out of the bits, the mantissa out of a
   quartic. Max error 2e-4, which is 6e-4 dB once scaled -- a thousandth of a
   pixel on this screen. */
static float cw_log2(float x)
{
    union { float f; uint32_t u; } v;
    v.f = x;
    if (v.u == 0u || (v.u & 0x80000000u)) return -60.f;   /* 0 or negative */
    float e = (float)((int)((v.u >> 23) & 0xFFu) - 127);
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;              /* m in [1,2) */
    const float m = v.f;
    const float p = (((-0.07915383f * m + 0.62884148f) * m - 2.08112870f) * m
                     + 4.02845070f) * m - 2.49680593f;
    return e + p;
}

#define CW_DB_PER_LOG2 3.01029996f   /* 10*log10(p) = 3.0103 * log2(p) */

/* ------------------------------------------------------------------ font -- */

/* 5x7 for the header line. The widget owns its pixels, so it is not held to
   the firmware's Terminal3x5: at three pixels a readout is a squint, at five
   it reads from standing height. Each glyph: its width, then seven rows, the
   leftmost pixel in bit 4. Capitals only, like the rest of the screen. */
typedef struct { char c; unsigned char w; unsigned char row[7]; } CwGlyph;

static const CwGlyph cw_font[] = {
    { ' ', 3, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
    { '0', 5, { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
    { '1', 5, { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { '2', 5, { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } },
    { '3', 5, { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E } },
    { '4', 5, { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
    { '5', 5, { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
    { '6', 5, { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } },
    { '7', 5, { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
    { '8', 5, { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
    { '9', 5, { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
    { 'A', 5, { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'B', 5, { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
    { 'C', 5, { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
    { 'D', 5, { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E } },
    { 'E', 5, { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
    { 'F', 5, { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
    { 'G', 5, { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
    { 'H', 5, { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'I', 5, { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { 'J', 5, { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C } },
    { 'K', 5, { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
    { 'L', 5, { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
    { 'M', 5, { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } },
    { 'N', 5, { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 } },
    { 'O', 5, { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'P', 5, { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
    { 'Q', 5, { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } },
    { 'R', 5, { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
    { 'S', 5, { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
    { 'T', 5, { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'U', 5, { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'V', 5, { 0x11, 0x11, 0x11, 0x0A, 0x0A, 0x04, 0x04 } },
    { 'W', 5, { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A } },
    { 'X', 5, { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
    { 'Y', 5, { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } },
    { 'Z', 5, { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },
    { '+', 5, { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } },
    { '-', 5, { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } },
    { '.', 2, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18 } },
    { '*', 5, { 0x00, 0x15, 0x0E, 0x1F, 0x0E, 0x15, 0x00 } },
    { '/', 5, { 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10 } },
    { '>', 5, { 0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10 } },
    { ':', 2, { 0x00, 0x18, 0x18, 0x00, 0x18, 0x18, 0x00 } },
};

#define CW_FONT_H 7
#define CW_NGLYPH ((int)(sizeof cw_font / sizeof cw_font[0]))

static const CwGlyph* cw_glyph(char c)
{
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (int i = 0; i < CW_NGLYPH; ++i)
        if (cw_font[i].c == c) return &cw_font[i];
    return &cw_font[0];                          /* unknown: a space */
}

/* ----------------------------------------------------------- framebuffer -- */

static void cw_px(CurveW* cw, int x, int y)
{
    if (x < 0 || y < 0 || x >= (int)cw->w || y >= (int)cw->h) return;
    cw->cur[y * CW_STRIDE + (x >> 3)] |= (unsigned char)(0x80u >> (x & 7));
}

static void cw_vrun(CurveW* cw, int x, int y0, int y1)
{
    if (y0 > y1) { const int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; ++y) cw_px(cw, x, y);
}

static int cw_text_w(const char* t)
{
    int w = 0;
    for (const char* p = t; *p; ++p) w += cw_glyph(*p)->w + (p[1] ? 1 : 0);
    return w;
}

static void cw_text(CurveW* cw, int x, int y, const char* t)
{
    for (; *t; ++t) {
        const CwGlyph* g = cw_glyph(*t);
        for (int r = 0; r < CW_FONT_H; ++r)
            for (int c = 0; c < g->w; ++c)
                if (g->row[r] & (0x10u >> c)) cw_px(cw, x + c, y + r);
        x += g->w + 1;
    }
}

/* A round dot of radius 2 -- thirteen pixels -- for the band under edit. */
static void cw_dot(CurveW* cw, int x, int y)
{
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            if (dx * dx + dy * dy <= 6) cw_px(cw, x + dx, y + dy);
}

/* ------------------------------------------------------------------ axis -- */

static void cw_build_axis(CurveW* cw, double sr)
{
    const int w = (int)cw->w;
    const float span = (float)(w > 1 ? w - 1 : 1);

    for (int x = 0; x < w; ++x) {
        const float f = CW_F0 * cw_exp2(CW_OCTAVES * (float)x / span);
        float om = 2.f * PI_F * f / (float)sr;
        if (om > PI_F) om = PI_F;                /* above Nyquist: hold the edge */
        sincos_pos(om,       &cw->sn1[x], &cw->cs1[x]);
        sincos_pos(om * 2.f, &cw->sn2[x], &cw->cs2[x]);
    }
    for (int b = 0; b < N_BANDS; ++b) {
        const float u = cw_log2(band_freq[b] / CW_F0) / CW_OCTAVES;
        int x = (int)(u * span + 0.5f);
        if (x < 0) x = 0;
        if (x > w - 1) x = w - 1;
        cw->bandx[b] = x;
    }
    cw->axis_w = w;
}

/* ---------------------------------------------------------------- render -- */

/* The exact magnitude of the cascade, from the coefficients the audio path is
   actually running: the product of |H_b(w)|^2 over the active bands, one
   logarithm per column instead of one per band. */
static float cw_db_at(const Biquad* f, int nb, const CurveW* cw, int x)
{
    float prod = 1.f;
    const float c1 = cw->cs1[x], s1 = cw->sn1[x];
    const float c2 = cw->cs2[x], s2 = cw->sn2[x];

    for (int b = 0; b < nb; ++b) {
        if (!f[b].active) continue;
        const float nr = f[b].b0 + f[b].b1 * c1 + f[b].b2 * c2;
        const float ni = -(f[b].b1 * s1 + f[b].b2 * s2);
        const float dr = 1.f + f[b].a1 * c1 + f[b].a2 * c2;
        const float di = -(f[b].a1 * s1 + f[b].a2 * s2);
        const float den = dr * dr + di * di;
        if (den > 1e-20f) prod *= (nr * nr + ni * ni) / den;
    }
    if (prod < 1e-12f) prod = 1e-12f;
    return CW_DB_PER_LOG2 * cw_log2(prod);
}

/* Design A, chosen by Remy from the mockups of 2026-11-03: a header line in
   5x7 (left, middle, right), then a one-pixel curve and nothing else -- no
   shading, no crosses. The band under edit gets a dotted column and a round
   dot on the curve; the others only a two-pixel tick on the bottom edge.
   On a page (band < 0) the curve stays, every band gets its tick, and the
   header says which page and what it holds. */
static void cw_render(CurveW* cw, const Biquad* filt, int band, int bypass,
                      const char* left, const char* middle, const char* right)
{
    memset(cw->cur, 0, CW_BYTES);

    const int w = (int)cw->w;
    const int top = cw->curve_y;
    const int ch = cw->curve_h;
    const int mid = cw->mid;
    const float ppd = (float)((ch - 1) / 2) / CW_DB_SPAN;   /* px per dB */

    if (cw->text_y >= 0) {
        if (left && *left)     cw_text(cw, 1, cw->text_y, left);
        if (middle && *middle) cw_text(cw, CW_MID_X, cw->text_y, middle);
        if (right && *right)   cw_text(cw, w - 1 - cw_text_w(right), cw->text_y, right);
    }

    /* 0 dB, one pixel in three */
    for (int x = 0; x < w; x += CW_DOT0) cw_px(cw, x, mid);

    /* the ticks on the bottom edge, for the bands not under edit */
    for (int b = 0; b < N_BANDS; ++b) {
        if (b == band) continue;
        cw_px(cw, cw->bandx[b], (int)cw->h - 1);
        cw_px(cw, cw->bandx[b], (int)cw->h - 2);
    }

    if (bypass) return;                          /* off: the 0 dB line alone */

    int ycurve[CW_MAXW];
    for (int x = 0; x < w; ++x) {
        const float db = cw_db_at(filt, N_BANDS, cw, x);
        int y = mid - (int)(db * ppd + (db >= 0.f ? 0.5f : -0.5f));
        if (y < top) y = top;
        if (y > top + ch - 1) y = top + ch - 1;
        ycurve[x] = y;
    }

    /* The stroke. A steep step between two columns is split half and half,
       the first half closing the column before and the second opening this
       one, so a slope reads as a line rather than as a staircase of posts. */
    for (int x = 0; x < w; ++x) {
        const int y = ycurve[x];
        if (x > 0) {
            const int p = ycurve[x - 1];
            if (y > p + 1) {
                const int m = (p + y) / 2;
                cw_vrun(cw, x - 1, p, m);
                cw_vrun(cw, x, m + 1, y);
                continue;
            }
            if (y < p - 1) {
                const int m = (p + y + 1) / 2;
                cw_vrun(cw, x - 1, m, p);
                cw_vrun(cw, x, y, m - 1);
                continue;
            }
        }
        cw_px(cw, x, y);
    }

    if (band >= 0 && band < N_BANDS) {
        const int bx = cw->bandx[band];
        for (int y = top; y < (int)cw->h; y += 2) cw_px(cw, bx, y);
        cw_dot(cw, bx, ycurve[bx]);
    }
}

/* --------------------------------------------------------- name editing -- */

/* Text at twice the size: each pixel of the 5x7 becomes a 2x2 block. */
static void cw_text2(CurveW* cw, int x, int y, const char* t)
{
    for (; *t; ++t) {
        const CwGlyph* g = cw_glyph(*t);
        for (int r = 0; r < CW_FONT_H; ++r)
            for (int c = 0; c < g->w; ++c)
                if (g->row[r] & (0x10u >> c)) {
                    cw_px(cw, x + 2 * c,     y + 2 * r);
                    cw_px(cw, x + 2 * c + 1, y + 2 * r);
                    cw_px(cw, x + 2 * c,     y + 2 * r + 1);
                    cw_px(cw, x + 2 * c + 1, y + 2 * r + 1);
                }
        x += 12;                                 /* fixed cells: the cursor lines up */
    }
}

/* The rename screen. The header says which memory and how to leave; below,
   the eight characters at double size in fixed cells, a dot on the baseline
   of every empty cell so the eight places can be counted, and a two-row bar
   under the cell the cursor is on. */
static void cw_render_name(CurveW* cw, const char* left, const char* right,
                           const char* name, int len, int cursor)
{
    memset(cw->cur, 0, CW_BYTES);
    const int w = (int)cw->w;
    if (cw->text_y >= 0) {
        if (left && *left)   cw_text(cw, 1, cw->text_y, left);
        if (right && *right) cw_text(cw, w - 1 - cw_text_w(right), cw->text_y, right);
    }
    const int cell = 12;
    const int x0 = (w - len * cell + 2) / 2;
    const int y0 = (cw->text_y >= 0) ? CW_FONT_H + 5 : 2;
    for (int i = 0; i < len; ++i) {
        const int x = x0 + i * cell;
        char one[2] = { name[i] ? name[i] : ' ', 0 };
        if (one[0] == ' ') {
            cw_px(cw, x + 4, y0 + 13); cw_px(cw, x + 5, y0 + 13);
        } else {
            cw_text2(cw, x, y0, one);
        }
        if (i == cursor)
            for (int dx = -1; dx < 11; ++dx) {
                cw_px(cw, x + dx, y0 + 16);
                cw_px(cw, x + dx, y0 + 17);
            }
    }
}

/* ------------------------------------------------------------------ send -- */

/* Only what changed, snapped out to whole bytes so the rows copy straight
   across: a needle moving inside one band costs a couple of hundred bytes
   instead of the six hundred a whole area takes. */
static int cw_flush(CurveW* cw, ALABS_HMI_Widget wh,
                    const ALABS_HMI_WidgetDraw* draw, double* tokens,
                    int mandatory)
{
    const int bw = ((int)cw->w + 7) / 8;
    int bc0 = bw, bc1 = -1, r0 = (int)cw->h, r1 = -1;

    for (int y = 0; y < (int)cw->h; ++y) {
        const unsigned char* a = cw->cur + y * CW_STRIDE;
        const unsigned char* b = cw->dev + y * CW_STRIDE;
        for (int c = 0; c < bw; ++c) {
            if (a[c] == b[c]) continue;
            if (c < bc0) bc0 = c;
            if (c > bc1) bc1 = c;
            if (y < r0) r0 = y;
            if (y > r1) r1 = y;
        }
    }
    if (bc1 < 0) return 0;                        /* nothing moved */

    const int x = bc0 * 8;
    const int stride = bc1 - bc0 + 1;
    int width = stride * 8;
    if (x + width > (int)cw->w) width = (int)cw->w - x;

    /* Pay by the row - but a picture leaves whole or waits: sent in pieces it tears on the
       screen. Only one that is more than the bucket will ever hold (the labels drink from it too)
       goes out by the rows it can afford, the rest staying dirty for the next period. The first
       frame of a showing is mandatory: until it lands the area is blank, which is worse than
       going into debt for one frame. */
    int rows = r1 - r0 + 1;
    if (!mandatory) {
        const double per_row = (double)stride / (double)CW_BYTES_TOKEN;
        int afford = (per_row > 0.0) ? (int)(*tokens / per_row) : 0;
        if (afford <= 0) return 0;
        if (afford < rows) {
            if (stride * rows <= CW_WHOLE_MAX) return 0;
            rows = afford;
        }
    }
    *tokens -= (double)(stride * rows) / (double)CW_BYTES_TOKEN;
    if (*tokens < 0.0) *tokens = 0.0;
    r1 = r0 + rows - 1;

    unsigned char buf[CW_MAXH * CW_STRIDE];
    for (int y = 0; y < rows; ++y)
        memcpy(buf + y * stride, cw->cur + (r0 + y) * CW_STRIDE + bc0, (size_t)stride);

    draw->draw_bitmap(draw->handle, wh, (uint16_t)x, (uint16_t)r0,
                      (uint16_t)width, (uint16_t)rows, buf);

    for (int y = r0; y <= r1; ++y)
        memcpy(cw->dev + y * CW_STRIDE + bc0, cw->cur + y * CW_STRIDE + bc0,
               (size_t)stride);
    return 1;
}

/* --------------------------------------------------------------- outside -- */

/* Called from widget_shown(), on a non real-time thread. The handle is stored
   last and with a release, so run() never sees it before the geometry. */
static void cw_shown(CurveW* cw, ALABS_HMI_Widget wh,
                     const ALABS_HMI_WidgetArea* area, int full)
{
    uint16_t w = area ? area->width  : 0;
    uint16_t h = area ? area->height : 0;
    if (w == 0 || h == 0) return;
    if (w > CW_MAXW) w = CW_MAXW;
    if (h > CW_MAXH) h = CW_MAXH;

    cw->full = full;
    cw->w = w;
    cw->h = h;
    /* header on top (7 rows), two blank rows, then the curve to the bottom.
       124 x 37 on the Dwarf: curve on rows 10..36, 0 dB on row 23. */
    if (h >= 24) { cw->text_y = 0; cw->curve_y = CW_FONT_H + 3; }
    else         { cw->text_y = -1; cw->curve_y = 0; }
    cw->curve_h = (int)h - cw->curve_y;
    cw->mid = cw->curve_y + (cw->curve_h - 1) / 2;

    if (cw->axis_w != (int)w) cw->axis_w = 0; /* rebuilt in run(), where sr is */

    /* "The plugin MUST redraw the whole area after this call": nothing of a
       previous showing is promised to still be there. */
    memset(cw->dev, 0xFF, CW_BYTES);          /* forces every byte to differ */
    cw->virgin = 1;
    cw->next_ms = 0.0;

    __atomic_store_n(&cw->handle, wh, __ATOMIC_RELEASE);
}

static void cw_hidden(CurveW* cw, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&cw->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&cw->handle, (ALABS_HMI_Widget)NULL,
                                    __ATOMIC_RELEASE);
}

#endif /* EQ10_CURVE_WIDGET_H */

/* remy-ui.h — the few shapes every screen of the board is made of, drawn on a
 * 128 x 64 one-bit picture AND written down, in order, in a display list.
 *
 * The picture goes to the Dwarf's screen. The list goes to the web page
 * (web-mirror.h), which redraws the same shapes with its own lines and
 * letters: no pixel travels. One call here does both, so the two can never
 * disagree.
 *
 * The list, as modgui/script.js reads it:
 *     1 x y w h ink              a rectangle       ink: 0 dark, 1 lit, 2 inverts
 *     2 font ink x+64 y+64 n c.. a word            font: RU_F4 .. RU_F57
 *     3 vertical x+64 y+64 len   a dotted line
 *     4 cx+64 cy+64 r dashed     a circle
 *     5 cx+64 cy+64 r k dashed   a ring's arc, from the top, clockwise, k/192 of a turn
 * A shape that does not fit in what is left of the list marks it overflowed:
 * such a list is never published, the page keeps the last whole one.
 */
#ifndef REMY_UI_H
#define REMY_UI_H
#include <stdint.h>
#include <string.h>
#include "stage-fonts.h"

#define RU_W       128
#define RU_H       64
#define RU_STRIDE  (RU_W / 8)
#define RU_BYTES   (RU_H * RU_STRIDE)
#define RU_LIST    1020            /* the room of a list, without its four header bytes */

enum { RU_DARK = 0, RU_LIT = 1, RU_INVERT = 2 };
enum { RU_F4 = 0, RU_F5, RU_FB, RU_F57, RU_FONTS };   /* small capitals, names, figures, the switch words */

typedef struct {
    uint8_t* fb;                   /* RU_BYTES, row by row, the left pixel in the high bit */
    uint8_t* list;                 /* RU_LIST bytes, or NULL: nothing is written down */
    int      n;                    /* bytes written */
    int      over;                 /* a shape did not fit */
} RuCanvas;

static inline const StFont* ru_font(int f)
{
    static const StFont* const F[RU_FONTS] = { &ST_F4, &ST_F5, &ST_FB, &ST_F57 };
    return F[f >= 0 && f < RU_FONTS ? f : 0];
}

/* what a word covers: the last letter does not carry its gap */
static inline int ru_width(int font, const char* t)
{
    const int n = (int)strlen(t);
    return n ? n * ru_font(font)->adv - 1 : 0;
}

static inline void ru_begin(RuCanvas* c, uint8_t* fb, uint8_t* list)
{
    c->fb = fb; c->list = list; c->n = 0; c->over = 0;
    memset(fb, 0, RU_BYTES);
}

/* room for `len` more bytes, or NULL (and the list is marked overflowed) */
static inline uint8_t* ru_note(RuCanvas* c, int len)
{
    if (!c->list) return NULL;
    if (c->n + len > RU_LIST) { c->over = 1; return NULL; }
    uint8_t* at = c->list + c->n;
    c->n += len;
    return at;
}

static inline void ru_px(RuCanvas* c, int x, int y, int ink)
{
    if (x < 0 || y < 0 || x >= RU_W || y >= RU_H) return;
    uint8_t* b = &c->fb[y * RU_STRIDE + (x >> 3)];
    const uint8_t bit = (uint8_t)(0x80u >> (x & 7));
    if (ink == RU_INVERT) *b ^= bit;
    else if (ink) *b |= bit;
    else *b &= (uint8_t)~bit;
}

static inline void ru_rect(RuCanvas* c, int x, int y, int w, int h, int ink)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > RU_W) w = RU_W - x;
    if (y + h > RU_H) h = RU_H - y;
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) ru_px(c, x + i, y + j, ink);
    uint8_t* at = ru_note(c, 6);                   /* written down even when empty: a bar at zero is still a bar */
    if (at) { at[0] = 1; at[1] = (uint8_t)x; at[2] = (uint8_t)y; at[3] = (uint8_t)w; at[4] = (uint8_t)h; at[5] = (uint8_t)ink; }
}

/* the outline of a box: top, bottom, left, right */
static inline void ru_frame(RuCanvas* c, int x, int y, int w, int h, int ink)
{
    if (w <= 0 || h <= 0) return;
    ru_rect(c, x, y, w, 1, ink);
    ru_rect(c, x, y + h - 1, w, 1, ink);
    ru_rect(c, x, y, 1, h, ink);
    ru_rect(c, x + w - 1, y, 1, h, ink);
}

static inline void ru_text(RuCanvas* c, int font, int x, int y, const char* t, int ink)
{
    const StFont* F = ru_font(font);
    const int n = (int)strlen(t);
    int at_x = x;
    for (int i = 0; i < n; ++i, at_x += F->adv) {
        int ch = (unsigned char)t[i];
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 95) ch = 32;
        const uint8_t* g = F->rows + (ch - 32) * F->h;
        for (int r = 0; r < F->h; ++r)
            for (int k = 0; k < 8; ++k)
                if (g[r] & (0x80 >> k)) ru_px(c, at_x + k, y + r, ink);
    }
    if (!n) return;
    uint8_t* at = ru_note(c, 6 + n);
    if (at) {
        at[0] = 2; at[1] = (uint8_t)font; at[2] = (uint8_t)ink;
        at[3] = (uint8_t)(x + 64); at[4] = (uint8_t)(y + 64); at[5] = (uint8_t)n;
        memcpy(at + 6, t, (size_t)n);
    }
}
static inline void ru_text_c(RuCanvas* c, int font, int cx, int y, const char* t, int ink)
{
    ru_text(c, font, cx - ru_width(font, t) / 2, y, t, ink);
}

/* one pixel in two, lit */
static inline void ru_dots(RuCanvas* c, int vertical, int x, int y, int len)
{
    if (len <= 0) return;
    for (int i = 0; i < len; i += 2) ru_px(c, vertical ? x : x + i, vertical ? y + i : y, RU_LIT);
    uint8_t* at = ru_note(c, 5);
    if (at) { at[0] = 3; at[1] = (uint8_t)(vertical != 0); at[2] = (uint8_t)(x + 64); at[3] = (uint8_t)(y + 64); at[4] = (uint8_t)len; }
}

/* the list is whole: its length and its Fletcher-16 in front, the rest blank.
   `out` is the four header bytes followed by the RU_LIST of the canvas. Returns
   0 when there is nothing to publish (empty, or overflowed). */
static inline int ru_seal(const RuCanvas* c, uint8_t header[4])
{
    unsigned a = 0, b = 0;
    if (!c->list || c->over || c->n == 0) return 0;
    for (int i = 0; i < c->n; ++i) { a = (a + c->list[i]) % 255; b = (b + a) % 255; }
    header[0] = (uint8_t)(c->n & 0xFF); header[1] = (uint8_t)(c->n >> 8);
    header[2] = (uint8_t)a; header[3] = (uint8_t)b;
    memset(c->list + c->n, 0, (size_t)(RU_LIST - c->n));
    return 1;
}

#endif /* REMY_UI_H */

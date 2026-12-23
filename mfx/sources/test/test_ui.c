/* test_ui.c — remy-ui.h (the shapes, the picture, the display list) and
   web-mirror.h (the list carried to the web page, byte by byte). */
#include <stdlib.h>
#include "remy-ui.h"
#include "web-mirror.h"
#include "check.h"

static int lit(const RuCanvas* c, int x, int y) { return (c->fb[y * RU_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1; }
static int count_lit(const RuCanvas* c) { int n = 0; for (int y = 0; y < RU_H; ++y) for (int x = 0; x < RU_W; ++x) n += lit(c, x, y); return n; }

static void shapes(void)
{
    uint8_t fb[RU_BYTES], list[4 + RU_LIST];
    RuCanvas c;
    ru_begin(&c, fb, list + 4);
    CHECK(count_lit(&c) == 0 && c.n == 0);

    ru_rect(&c, 10, 5, 4, 3, RU_LIT);
    CHECK(count_lit(&c) == 12 && lit(&c, 10, 5) && lit(&c, 13, 7) && !lit(&c, 14, 7));
    CHECK(c.n == 6 && c.list[0] == 1 && c.list[1] == 10 && c.list[2] == 5 && c.list[3] == 4 && c.list[4] == 3 && c.list[5] == RU_LIT);

    ru_rect(&c, 11, 5, 2, 3, RU_INVERT);                    /* inverting puts two columns out */
    CHECK(count_lit(&c) == 6 && !lit(&c, 11, 6) && lit(&c, 10, 6));
    ru_rect(&c, 10, 5, 4, 3, RU_DARK);
    CHECK(count_lit(&c) == 0);

    ru_rect(&c, -3, 60, 10, 10, RU_LIT);                    /* cut at the edges, and written down as cut */
    CHECK(count_lit(&c) == 7 * 4);
    CHECK(c.list[c.n - 6] == 1 && c.list[c.n - 5] == 0 && c.list[c.n - 4] == 60 && c.list[c.n - 3] == 7 && c.list[c.n - 2] == 4);

    const int before = c.n;
    ru_rect(&c, 31, 47, 0, 3, RU_LIT);                      /* a bar at zero draws nothing but is still in the list */
    CHECK(count_lit(&c) == 28 && c.n == before + 6 && c.list[before + 3] == 0);

    ru_begin(&c, fb, list + 4);
    ru_frame(&c, 2, 2, 5, 4, RU_LIT);                       /* 5 x 4 outline: 14 pixels, four rectangles */
    CHECK(count_lit(&c) == 14 && !lit(&c, 3, 3) && c.n == 24);

    ru_begin(&c, fb, list + 4);
    ru_text(&c, RU_F4, 20, 10, "LP", RU_LIT);
    CHECK(ru_width(RU_F4, "LP") == 7 && ru_width(RU_FB, "0.50") == 23 && ru_width(RU_F57, "") == 0);
    CHECK(c.n == 8 && c.list[0] == 2 && c.list[1] == RU_F4 && c.list[2] == RU_LIT && c.list[3] == 20 + 64 && c.list[4] == 10 + 64 && c.list[5] == 2 && c.list[6] == 'L' && c.list[7] == 'P');
    CHECK(count_lit(&c) > 0 && lit(&c, 20, 10));            /* the stem of the L */
    const int n_text = count_lit(&c);
    ru_begin(&c, fb, list + 4);
    ru_text_c(&c, RU_F4, 23, 10, "LP", RU_LIT);             /* centred on 23: starts at 23 - 7/2 = 20 */
    CHECK(count_lit(&c) == n_text && c.list[3] == 20 + 64);
    ru_text(&c, RU_F5, 0, 30, "", RU_LIT);                  /* nothing to say: nothing written */
    CHECK(c.n == 8);

    ru_begin(&c, fb, list + 4);
    ru_dots(&c, 0, 11, 17, 41);                             /* one pixel in two: 21 of 41 */
    CHECK(count_lit(&c) == 21 && lit(&c, 11, 17) && !lit(&c, 12, 17) && lit(&c, 51, 17));
    CHECK(c.n == 5 && c.list[0] == 3 && c.list[1] == 0 && c.list[2] == 11 + 64 && c.list[4] == 41);
}

static void sealing(void)
{
    uint8_t fb[RU_BYTES], list[4 + RU_LIST];
    RuCanvas c;
    ru_begin(&c, fb, list + 4);
    CHECK(!ru_seal(&c, list));                               /* empty: nothing to publish */
    ru_rect(&c, 1, 2, 3, 4, RU_LIT);
    memset(list + 4 + c.n, 0xEE, 20);                        /* what an older, longer list left behind */
    CHECK(ru_seal(&c, list));
    unsigned a = 0, b = 0;
    for (int i = 0; i < 6; ++i) { a = (a + list[4 + i]) % 255; b = (b + a) % 255; }
    CHECK(list[0] == 6 && list[1] == 0 && list[2] == a && list[3] == b);
    CHECK(list[4 + 6] == 0 && list[4 + 25] == 0);            /* the rest is blank */

    ru_begin(&c, fb, list + 4);                              /* too much: marked, never published */
    for (int i = 0; i < 200; ++i) ru_rect(&c, 0, 0, 1, 1, RU_LIT);
    CHECK(c.over && c.n <= RU_LIST && !ru_seal(&c, list));
}

/* the page, as modgui/script.js keeps it */
static uint8_t page[WM_BYTES];
static int values_seen;
static void page_takes(float* const* port)
{
    for (int k = 0; k < WM_PORTS; ++k) {
        const int x = (int)(*port[k] + 0.5f) - 1;
        if (x < 0) continue;
        page[(x / 256) * 32 + k] = (uint8_t)(x % 256);
    }
}

static void mirror(void)
{
    static WebMirror w;
    static float out[WM_PORTS];
    float* port[WM_PORTS];
    uint8_t list[WM_BYTES];
    const double dt = 128.0 / 48000.0;
    for (int k = 0; k < WM_PORTS; ++k) port[k] = &out[k];
    for (int i = 0; i < WM_BYTES; ++i) list[i] = (uint8_t)(i * 7 + 3);
    wm_init(&w);

    CHECK(!wm_watched(&w, 0.0f, dt));                        /* nobody yet */
    CHECK(!wm_watched(&w, 0.0f, dt));
    CHECK(wm_watched(&w, 1.0f, dt));                         /* the heartbeat moves: a page */
    for (int i = 0; i < 100; ++i) CHECK(wm_watched(&w, 1.0f, dt));
    int still = 1;
    for (int i = 0; i < 1200; ++i) still = wm_watched(&w, 1.0f, dt);   /* 3 s without a beat */
    CHECK(!still);
    CHECK(wm_watched(&w, 2.0f, dt));

    /* a whole list reaches the page: 32 bytes an output, one every WM_FAST_S */
    wm_init(&w); memset(page, 0, sizeof page);
    int blocks = 0;
    while (memcmp(page, list, WM_BYTES) && blocks < 4000) { wm_send(&w, list, port, dt, WM_FAST_S); page_takes(port); ++blocks; }
    CHECK(!memcmp(page, list, WM_BYTES));
    CHECK(blocks * dt > 31 * WM_FAST_S && blocks * dt < 34 * WM_FAST_S);
    (void)values_seen;

    /* one byte changes: it is the next thing said on its output, and only it is new */
    list[5 * 32 + 9] ^= 0x55;
    for (int i = 0; i < 40; ++i) { wm_send(&w, list, port, dt, WM_FAST_S); page_takes(port); }
    CHECK(!memcmp(page, list, WM_BYTES));
    CHECK((int)(out[9] + 0.5f) - 1 == 5 * 256 + list[5 * 32 + 9]);

    /* nothing changes: every other turn an output repeats its next byte, so a lost value is repaired */
    page[3 * 32 + 9] = 0xAA;                                 /* lost on the way */
    for (int i = 0; i < 32 * 2 * 40; ++i) { wm_send(&w, list, port, dt, WM_FAST_S); page_takes(port); }
    CHECK(!memcmp(page, list, WM_BYTES));

    /* a new page knows nothing: after wm_watched() saw the heartbeat start again, all is said again */
    wm_watched(&w, 5.0f, dt); wm_watched(&w, 6.0f, dt);
    memset(page, 0, sizeof page);
    CHECK(wm_watched(&w, 1.0f, dt));                         /* it went back: a page was reloaded */
    for (int i = 0; i < 1100; ++i) { wm_send(&w, list, port, dt, WM_FAST_S); page_takes(port); }
    CHECK(!memcmp(page, list, WM_BYTES));
}

int main(void)
{
    shapes();
    sealing();
    mirror();
    return checks_done("remy-ui and web-mirror");
}

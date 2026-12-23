/* test_kit.c — stage-kit.h: the frame every page shares, measured on the picture. */
#include <stdlib.h>
#include "stage-kit.h"
#include "check.h"

static uint8_t fb[RU_BYTES];
static RuCanvas c;
static int lit(int x, int y) { return (c.fb[y * RU_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1; }
static int count(int x, int y, int w, int h) { int n = 0; for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) n += lit(i, j); return n; }

static void top(void)
{
    const char* const name[3] = { "ROW 1/2", "SPREAD", "AMOUNT" };
    const int none[3] = { 0, 0, 0 }, mid[3] = { 0, 1, 0 };
    ru_begin(&c, fb, NULL);
    sk_top(&c, name, none);
    CHECK(count(0, SK_TOP_RULE, RU_W, 1) == RU_W);              /* the rule runs the whole width */
    CHECK(count(42, 0, 1, SK_TOP_H) == SK_TOP_H && count(85, 0, 1, SK_TOP_H) == SK_TOP_H);   /* the two bars between the cells */
    CHECK(count(0, 8, RU_W, 1) == 0 && count(0, 10, RU_W, 1) == 0);
    const int words = count(0, 0, RU_W, SK_TOP_H) - 2 * SK_TOP_H;
    CHECK(words > 0);
    ru_begin(&c, fb, NULL);
    sk_top(&c, name, mid);                                      /* a lit cell: the same word, cut out of a full cell */
    CHECK(count(43, 0, SK_CELL_W, SK_TOP_H) > SK_CELL_W * SK_TOP_H / 2);
    CHECK(count(0, 0, 42, SK_TOP_H) + count(86, 0, 42, SK_TOP_H) < words);
}

static void bottom(void)
{
    ru_begin(&c, fb, NULL);
    sk_bottom(&c, "NAV", "DOUBLE", 0, 1);
    CHECK(count(0, SK_FOOT_Y, RU_W, 1) == RU_W && count(63, SK_FOOT_Y + 1, 1, 11) == 11);
    CHECK(count(65, SK_FOOT_Y + 2, 63, 10) > 63 * 10 / 2);      /* the right cell is lit */
    CHECK(count(1, SK_FOOT_Y + 2, 62, 10) < 62 * 10 / 4);       /* the left one is not */
    CHECK(count(0, SK_FOOT_Y + 1, 63, 1) == 0);                 /* a dark line between the rule and a lit cell */
    const int nav = count(0, SK_FOOT_Y + 1, 63, 11);

    ru_begin(&c, fb, NULL);                                     /* a word too long for its cell loses its end, not its place */
    sk_bottom(&c, "ABCDEFGHIJKLMNOP", "", 0, 0);
    CHECK(count(63, SK_FOOT_Y + 1, 1, 11) == 11 && count(64, SK_FOOT_Y + 1, 64, 11) == 0);
    CHECK(count(0, SK_FOOT_Y + 1, 1, 11) == 0 && count(62, SK_FOOT_Y + 1, 1, 11) == 0);

    ru_begin(&c, fb, NULL);                                     /* the hold: the cell fills from the left, inverting what is there */
    sk_bottom(&c, "NAV", "DOUBLE", 0, 0);
    sk_hold_fill(&c, 0, 0.0f);
    CHECK(count(0, SK_FOOT_Y + 1, 63, 11) == nav);
    sk_hold_fill(&c, 0, 0.5f);
    CHECK(count(1, SK_FOOT_Y + 2, 31, 10) > 31 * 10 / 2 && lit(1, SK_FOOT_Y + 2) && !lit(33, SK_FOOT_Y + 2));
    sk_hold_fill(&c, 0, 0.5f);                                  /* twice is back to nothing */
    CHECK(count(0, SK_FOOT_Y + 1, 63, 11) == nav);
    sk_hold_fill(&c, 0, 7.0f);                                  /* never past its own cell */
    CHECK(lit(62, SK_FOOT_Y + 2) && count(64, SK_FOOT_Y + 2, 1, 10) == 0);
}

static void lines(void)
{
    ru_begin(&c, fb, NULL);
    sk_bar(&c, SK_BAR_X, 12, SK_BAR_W, 7, 0.0f);                /* never quite empty: one column */
    CHECK(count(SK_BAR_X + 1, 13, SK_BAR_W - 2, 5) == 5);
    ru_begin(&c, fb, NULL);
    sk_bar(&c, SK_BAR_X, 12, SK_BAR_W, 7, 5.0f);                /* nor more than full */
    CHECK(count(SK_BAR_X, 12, SK_BAR_W, 7) == SK_BAR_W * 7 && count(SK_BAR_X + SK_BAR_W, 12, 4, 7) == 0);
    ru_begin(&c, fb, NULL);
    sk_bar(&c, SK_BAR_X, 12, SK_BAR_W, 7, 0.5f);
    CHECK(count(SK_BAR_X + 1, 13, SK_BAR_W - 2, 5) == 16 * 5);

    ru_begin(&c, fb, NULL);
    sk_line(&c, SK_ROW_Y, "TIME", "400MS", 0);
    CHECK(count(RU_W - 1, SK_ROW_Y, 1, SK_ROW_H) > 0);          /* the value ends on the right edge */
    CHECK(count(RU_W - ru_width(RU_F5, "400MS") - 3, SK_ROW_Y, 3, SK_ROW_H) == 0);
    const int plain = count(0, SK_ROW_Y, SK_NAME_W, SK_ROW_H);
    ru_begin(&c, fb, NULL);
    sk_line(&c, SK_ROW_Y, "TIME", "400MS", 1);                  /* pointed at: the name's part is lit, the value is not */
    CHECK(count(0, SK_ROW_Y, SK_NAME_W, SK_ROW_H) == SK_NAME_W * SK_ROW_H - plain);
    CHECK(count(SK_NAME_W, SK_ROW_Y, 3, SK_ROW_H) == 0);
}

static void boxes(void)
{
    ru_begin(&c, fb, NULL);
    ru_rect(&c, 0, 0, RU_W, RU_H, RU_LIT);
    sk_banner(&c, "SAVED", "U3", -1.0f);                        /* a box wide enough for its widest line, a dark margin round it */
    {
        const int w = ru_width(RU_FB, "SAVED") + 12, x = 64 - (w + 1) / 2;
        CHECK(count(x, 16, w, 1) == w && count(x - 1, 15, w + 2, 1) == 0 && count(x - 2, 15, 1, 32) == 32);
        CHECK(count(0, 46, RU_W, 1) == RU_W - (w + 2));         /* nothing under the box: no gauge was asked for */
    }
    ru_begin(&c, fb, NULL);
    sk_badge(&c, "FX OFF");
    CHECK(count(0, 0, RU_W, 21) == 0 && count(0, 40, RU_W, 24) == 0 && count(40, 22, 47, 1) == 47);
    ru_begin(&c, fb, NULL);
    sk_name_tag(&c, "STAGE");                                   /* hangs from the top edge, centred */
    {
        const int w = ru_width(RU_F57, "STAGE") + 10, x = 64 - (w + 1) / 2;
        CHECK(count(x, 0, w, 1) == w && count(0, 0, x, 12) == 0 && count(0, 12, RU_W, 52) == 0);
    }
}

int main(void)
{
    top(); bottom(); lines(); boxes();
    return checks_done("test_kit");
}

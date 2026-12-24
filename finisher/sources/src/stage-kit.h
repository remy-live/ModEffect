/* stage-kit.h — the frame every drawn page of the board shares, on a 128 x 64
 * picture (remy-ui.h): three encoder cells across the top, two switch cells
 * across the bottom, and between them whatever the page is about.
 *
 *      0         43        86       127
 *      +---------+---------+---------+   0
 *      |  enc 1  |  enc 2  |  enc 3  |       what each encoder turns
 *      +---------+---------+---------+   9   a rule
 *      |                             |  11   the body: four lines of ten,
 *      |                             |       or anything else
 *      +--------------+--------------+  52   a rule
 *      |   switch 1   |   switch 2   |       what each foot does -- or, on a page
 *      +--------------+--------------+  63   without feet, one line of state (sk_status)
 *
 * A cell is LIT (white on the device, drawn inverted) when what it names is
 * active: an effect that is on, a foot that is down, the encoder in hand.
 */
#ifndef STAGE_KIT_H
#define STAGE_KIT_H

#include <stdio.h>
#include <string.h>
#include "remy-ui.h"

#define SK_CELL_W    42          /* an encoder cell; the three sit at 0, 43, 86 */
#define SK_TOP_H     8
#define SK_TOP_RULE  9
#define SK_ROW_Y     11          /* the first line of the body */
#define SK_ROW_H     10
#define SK_NAME_W    50          /* a line's name: the part a pointed line lights */
#define SK_BAR_X     53
#define SK_BAR_W     35
#define SK_FOOT_Y    52          /* the rule above the two switch cells */

static const int SK_CELL_X[3] = { 0, 43, 86 };

static inline int sk_round(float x) { return (int)(x >= 0.0f ? x + 0.5f : x - 0.5f); }

/* the three encoder cells */
static inline void sk_top(RuCanvas* c, const char* const name[3], const int lit[3])
{
    for (int k = 0; k < 3; ++k) {
        if (lit[k]) ru_rect(c, SK_CELL_X[k], 0, SK_CELL_W, SK_TOP_H, RU_LIT);
        ru_text_c(c, RU_F4, SK_CELL_X[k] + SK_CELL_W / 2, 1, name[k], !lit[k]);
    }
    ru_rect(c, SK_CELL_X[1] - 1, 0, 1, SK_TOP_H, RU_LIT);
    ru_rect(c, SK_CELL_X[2] - 1, 0, 1, SK_TOP_H, RU_LIT);
    ru_rect(c, 0, SK_TOP_RULE, RU_W, 1, RU_LIT);
}

/* the two switch cells; a word too long for its cell loses its end */
static inline void sk_bottom(RuCanvas* c, const char* left, const char* right, int lit_left, int lit_right)
{
    const char* word[2] = { left, right };
    const int x[2] = { 0, 64 }, w[2] = { 63, 64 }, lit[2] = { lit_left, lit_right };
    ru_rect(c, 0, SK_FOOT_Y, RU_W, 1, RU_LIT);
    ru_rect(c, 63, SK_FOOT_Y + 1, 1, 11, RU_LIT);
    for (int k = 0; k < 2; ++k) {
        char t[12];
        snprintf(t, sizeof t, "%s", word[k]);
        while (ru_width(RU_F57, t) > w[k] - 2) t[strlen(t) - 1] = '\0';
        if (lit[k]) ru_rect(c, x[k] + 1, SK_FOOT_Y + 2, w[k] - 1, 10, RU_LIT);
        if (t[0]) ru_text(c, RU_F57, x[k] + (w[k] - ru_width(RU_F57, t)) / 2, SK_FOOT_Y + 3, t, !lit[k]);
    }
}

/* the bottom band of a page that has no foot (a plugin made for a sub-page, where the two switches
   belong to somebody else): one line of state under the same rule. `right` is lit when it is the thing
   to notice. */
static inline void sk_status(RuCanvas* c, const char* left, const char* mid, const char* right, int lit_right)
{
    const int w = ru_width(RU_F5, right);
    ru_rect(c, 0, SK_FOOT_Y, RU_W, 1, RU_LIT);
    ru_text(c, RU_F5, 2, SK_FOOT_Y + 3, left, RU_LIT);
    ru_text_c(c, RU_F5, RU_W / 2, SK_FOOT_Y + 3, mid, RU_LIT);
    if (lit_right) ru_rect(c, RU_W - 6 - w, SK_FOOT_Y + 2, w + 6, 10, RU_LIT);
    ru_text(c, RU_F5, RU_W - 3 - w, SK_FOOT_Y + 3, right, lit_right ? RU_DARK : RU_LIT);
}

/* a switch kept down: its cell fills from the left as the hold runs */
static inline void sk_hold_fill(RuCanvas* c, int right, float done)
{
    const int x = right ? 65 : 1, room = right ? 63 : 62;
    if (done <= 0.0f) return;
    if (done > 1.0f) done = 1.0f;
    ru_rect(c, x, SK_FOOT_Y + 2, sk_round((float)room * done), 10, RU_INVERT);
}

/* a framed gauge, never quite empty */
static inline void sk_bar(RuCanvas* c, int x, int y, int w, int h, float frac)
{
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    ru_frame(c, x, y, w, h, RU_LIT);
    int fill = (int)((float)(w - 2) * frac);
    if (fill < 1) fill = 1;
    ru_rect(c, x + 1, y + 1, fill, h - 2, RU_LIT);
}

/* one line of the body: its name (lit when pointed at), and its value at the right edge */
static inline void sk_line(RuCanvas* c, int y, const char* name, const char* value, int here)
{
    if (here) ru_rect(c, 0, y, SK_NAME_W, SK_ROW_H, RU_LIT);
    ru_text(c, RU_F5, 2, y + 1, name, !here);
    ru_text(c, RU_F5, RU_W - ru_width(RU_F5, value), y + 1, value, RU_LIT);
}

/* a message over the page: a title, a line under it and, when `bar` is not negative, a gauge under the box */
static inline void sk_banner(RuCanvas* c, const char* title, const char* body, float bar)
{
    const int wt = ru_width(RU_FB, title), wb = ru_width(RU_F5, body);
    const int w = (wt > wb ? wt : wb) + 12, x = 64 - (w + 1) / 2;
    ru_rect(c, x - 1, 15, w + 2, 32, RU_DARK);
    ru_frame(c, x, 16, w, 30, RU_LIT);
    ru_frame(c, x + 2, 18, w - 4, 26, RU_LIT);
    ru_text_c(c, RU_FB, 64, 20, title, RU_LIT);
    ru_text_c(c, RU_F5, 64, 34, body, RU_LIT);
    if (bar >= 0.0f) {
        ru_frame(c, 30, 46, 68, 5, RU_LIT);
        ru_rect(c, 31, 47, (int)((bar > 1.0f ? 1.0f : bar) * 66.0f), 3, RU_LIT);
    }
}

/* a single word over the page: a state the whole page is in */
static inline void sk_badge(RuCanvas* c, const char* word)
{
    const int w = ru_width(RU_FB, word) + 12, x = 64 - (w + 1) / 2;
    ru_rect(c, x - 1, 21, w + 2, 20, RU_DARK);
    ru_frame(c, x, 22, w, 18, RU_LIT);
    ru_frame(c, x + 2, 24, w - 4, 14, RU_LIT);
    ru_text_c(c, RU_FB, 64, 26, word, RU_LIT);
}

/* the name of the page, on a tab hung from the top edge */
static inline void sk_name_tag(RuCanvas* c, const char* name)
{
    const int w = ru_width(RU_F57, name) + 10, x = 64 - (w + 1) / 2;
    ru_rect(c, x - 1, 0, w + 2, 12, RU_DARK);
    ru_rect(c, x, 0, w, 10, RU_LIT);
    ru_rect(c, x + 1, 10, w - 2, 1, RU_LIT);
    ru_text_c(c, RU_F57, 64, 2, name, RU_DARK);
}

#endif /* STAGE_KIT_H */

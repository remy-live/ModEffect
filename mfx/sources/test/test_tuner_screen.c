/* test_tuner_screen.c — the tuner's body as tuner_screen.c draws it, read
   back from the display list (what the web page gets). */
#include <string.h>
#include "tuner_screen.h"
#include "check.h"

static uint8_t fb[RU_BYTES], list[RU_LIST];
static RuCanvas c;

/* is there a word `t` in the list, and where */
static int word_at(const char* t, int* x, int* y, int* font)
{
    const int n = (int)strlen(t);
    for (int i = 0; i < c.n; ) {
        const uint8_t* b = c.list + i;
        if (b[0] == 1) i += 6;
        else if (b[0] == 2) {
            if (b[5] == n && !memcmp(b + 6, t, (size_t)n)) { *font = b[1]; *x = b[3] - 64; *y = b[4] - 64; return 1; }
            i += 6 + b[5];
        } else if (b[0] == 3) i += 5;
        else return 0;
    }
    return 0;
}
static int has_rect(int x, int y, int w, int h, int ink)
{
    for (int i = 0; i < c.n; ) {
        const uint8_t* b = c.list + i;
        if (b[0] == 1) { if (b[1] == x && b[2] == y && b[3] == w && b[4] == h && b[5] == ink) return 1; i += 6; }
        else if (b[0] == 2) i += 6 + b[5];
        else if (b[0] == 3) i += 5;
        else return 0;
    }
    return 0;
}
static void draw(TunerScreen* s, const TunerView* v, double dt)
{
    ru_begin(&c, fb, list);
    tsc_body(s, &c, v, dt);
    tsc_notice(&c, v);
}

int main(void)
{
    TunerScreen s;
    TunerView v;
    int x, y, f;

    /* nothing heard: three dashes, the scale, the empty box, a hollow needle that falls to its rest */
    tsc_init(&s);
    memset(&v, 0, sizeof v); v.mode_auto = 1;
    draw(&s, &v, 0.04);
    CHECK(word_at("- - -", &x, &y, &f) && f == RU_FB && x == 50 && y == 18);
    CHECK(has_rect(6, 47, 116, 1, RU_LIT));                          /* the scale */
    CHECK(has_rect(7, 44, 1, 7, RU_LIT) && has_rect(121, 44, 1, 7, RU_LIT) && has_rect(64, 47, 1, 1, RU_LIT));
    CHECK(has_rect(56, 42, 17, 10, RU_DARK) && has_rect(56, 42, 17, 1, RU_LIT));
    for (int i = 0; i < 200; ++i) draw(&s, &v, 0.04);
    CHECK(s.nx < -49.5 && s.nx > -50.5);
    CHECK(has_rect(6, 41, 3, 11, RU_LIT) && has_rect(7, 42, 1, 9, RU_DARK));   /* at -50 cents: x = 7 */

    /* a note, 6 cents sharp: its octave, the cents on the right, a full needle */
    v.have_pitch = 1; v.note_midi = 45; v.cents = 6.0f;              /* A2 */
    for (int i = 0; i < 200; ++i) draw(&s, &v, 0.04);
    CHECK(word_at("2", &x, &y, &f) && f == RU_F5 && x == 75 && y == 26);
    CHECK(word_at("+6", &x, &y, &f) && f == RU_FB && x + ru_width(RU_FB, "+6") - 1 == 124 && y == 18);
    CHECK(!word_at("- - -", &x, &y, &f));
    CHECK(has_rect(70, 41, 3, 11, RU_LIT));                          /* 64 + 6 * 57 / 50 = 71, the needle from 70 */

    /* flat: the cents go to the left */
    v.cents = -12.0f;
    for (int i = 0; i < 200; ++i) draw(&s, &v, 0.04);
    CHECK(word_at("-12", &x, &y, &f) && x == 3);

    /* in tune: the box fills, no figure */
    v.cents = 1.0f; v.in_tune = 1;
    for (int i = 0; i < 200; ++i) draw(&s, &v, 0.04);
    CHECK(has_rect(56, 42, 17, 10, RU_LIT) && !word_at("+1", &x, &y, &f));
    CHECK(s.tin > 1.0);

    /* far off: "++", not a number */
    v.in_tune = 0; v.cents = 70.0f;
    for (int i = 0; i < 200; ++i) draw(&s, &v, 0.04);
    CHECK(word_at("++", &x, &y, &f));

    /* string by string: the row of six, the one aimed at inverted, everything six rows lower */
    v.mode_auto = 0; v.target = 2; v.have_pitch = 0;
    draw(&s, &v, 0.04);
    CHECK(has_rect(11 + 2 * 21 - 7, 10, 17, 9, RU_LIT));
    CHECK(word_at("- - -", &x, &y, &f) && y == 24);

    /* muted: the body framed; a change just made: its word, framed twice, last in the list */
    v.muted = 1; v.flash = "MUTE";
    draw(&s, &v, 0.04);
    CHECK(has_rect(0, 9, 128, 1, RU_LIT) && has_rect(0, 52, 128, 1, RU_LIT) && has_rect(0, 9, 1, 44, RU_LIT) && has_rect(127, 9, 1, 44, RU_LIT));
    CHECK(word_at("MUTED", &x, &y, &f) && f == RU_FB && y == 26 && x == 64 - ru_width(RU_FB, "MUTED") / 2);
    CHECK(c.list[c.n - 5 - 6] == 2);                                 /* the notice's word closes the list */
    v.flash = "STR A";
    draw(&s, &v, 0.04);
    CHECK(word_at("STRING A", &x, &y, &f));
    CHECK(!c.over);

    return checks_done("tuner screen");
}

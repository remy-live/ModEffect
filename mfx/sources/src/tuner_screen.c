/* tuner_screen.c — see tuner_screen.h. Everything goes through remy-ui.h, so
 * the web page gets the same tuner as the Dwarf; only the big letter, built
 * of blocks, stays a matter of pixels. */

#include <string.h>
#include "tuner_screen.h"
#include "tsc_font.inc"

static const char* const kName[12] = { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
static const char kString[6] = { 'E', 'A', 'D', 'G', 'B', 'E' };

#define SCALE_Y   47
#define NOTE_Y    13     /* the big letter; six rows lower when the string row is shown */
#define NOTE_K    3
#define STRINGS_Y 10     /* the row E A D G B E, string by string */
#define MSG_Y     22     /* a notice: a framed word over the note */
#define MSG_H     18

static void cat(char* d, const char* a, int cap)
{
    int n = (int)strlen(d), k = 0;
    while (a[k] && n < cap - 1) d[n++] = a[k++];
    d[n] = 0;
}

/* a letter of the 5 x 7 face, each dot a block of k x k */
static void glyph(RuCanvas* c, int ch, int x, int y, int k)
{
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch < 32 || ch > 95) ch = 32;
    for (int r = 0; r < 7; r++)
        for (int q = 0; q < 5; q++)
            if (TSC_FONT[ch - 32][r] & (0x10u >> q))
                for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) ru_px(c, x + q * k + i, y + r * k + j, RU_LIT);
}

static int xpos(double c)
{
    if (c > 50.0) c = 50.0;
    if (c < -50.0) c = -50.0;
    return 64 + (int)(c * 57.0 / 50.0 + (c < 0 ? -0.5 : 0.5));
}

static void scale(RuCanvas* c)
{
    ru_rect(c, 6, SCALE_Y, 116, 1, RU_LIT);
    for (int cents = -50; cents <= 50; cents += 10) {
        const int x = xpos((double)cents);
        const int h = cents == 0 ? 0 : (cents == 50 || cents == -50 || cents == 20 || cents == -20) ? 3 : 1;
        ru_rect(c, x, SCALE_Y - h, 1, 2 * h + 1, RU_LIT);
    }
}

/* the parking box: +/-5 cents around the centre. The needle glides into it;
   when in tune it fills. */
#define BOX_X   56
#define BOX_Y   42
#define BOX_W   17
#define BOX_H   10
static void park_box(RuCanvas* c, int filled)
{
    if (filled) ru_rect(c, BOX_X, BOX_Y, BOX_W, BOX_H, RU_LIT);
    else {   /* empty and clean: no scale line or tick running through it */
        ru_rect(c, BOX_X, BOX_Y, BOX_W, BOX_H, RU_DARK);
        ru_frame(c, BOX_X, BOX_Y, BOX_W, BOX_H, RU_LIT);
    }
}

static void needle(RuCanvas* c, double cents, int hollow)
{
    const int x = xpos(cents);
    ru_rect(c, x - 1, SCALE_Y - 6, 3, 11, RU_LIT);
    if (hollow) ru_rect(c, x, SCALE_Y - 5, 1, 9, RU_DARK);
}

/* the needle has a mass: it cannot jump, it travels. Small steps, so the
   spring stays stable whatever the frame rate. */
static void needle_step(TunerScreen* s, double target, double dt)
{
    const double w = 2.0 * 3.14159265358979 * TSC_NEEDLE_HZ;
    int n = (int)(dt / 0.002) + 1, i;
    double h;
    if (n > 200) n = 200;
    h = dt / (double)n;
    for (i = 0; i < n; i++) {
        const double a = w * w * (target - s->nx) - 2.0 * TSC_NEEDLE_ZETA * w * s->nv;
        s->nv += a * h;
        s->nx += s->nv * h;
    }
    if (s->nx > 60.0) { s->nx = 60.0; s->nv = 0.0; }
    if (s->nx < -60.0) { s->nx = -60.0; s->nv = 0.0; }
}

static int round_cents(float c)
{
    int r = (int)(c + (c < 0.0f ? -0.5f : 0.5f));
    if (r > 99) r = 99;
    if (r < -99) r = -99;
    return r;
}
static void cents_str(char* b, int c)
{
    int n = 0, a = c < 0 ? -c : c;
    b[n++] = c < 0 ? '-' : '+';
    if (a >= 10) b[n++] = (char)('0' + a / 10);
    b[n++] = (char)('0' + a % 10);
    b[n] = 0;
}

/* the change that just happened, said in words */
static void flash_words(char* out, const char* f, int cap)
{
    out[0] = 0;
    if (!strcmp(f, "MUTE"))       cat(out, "MUTED", cap);
    else if (!strcmp(f, "SOUND")) cat(out, "SOUND ON", cap);
    else if (!strcmp(f, "AUTO"))  cat(out, "MODE AUTO", cap);
    else if (!strcmp(f, "LATCH")) cat(out, "MODE LATCH", cap);
    else if (!strncmp(f, "STR ", 4)) { cat(out, "STRING ", cap); cat(out, f + 4, cap); }
    else cat(out, f, cap);
}

static void hint_words(char* out, const TunerView* v, int cap)
{
    char one[2];
    out[0] = 0;
    cat(out, "RELEASE: ", cap);
    switch (v->hint) {
    case 1:
        one[0] = kString[(v->target + 1) % 6]; one[1] = 0;
        cat(out, "STRING ", cap); cat(out, one, cap);
        break;
    case 2: cat(out, v->mode_auto ? "MODE STRING" : "MODE AUTO", cap); break;
    default: cat(out, "NOTHING", cap); break;
    }
}

/* string by string: the six of them, the one aimed at inverted */
static void draw_strings(RuCanvas* c, const TunerView* v)
{
    for (int i = 0; i < 6; i++) {
        const int x = 11 + i * 21;
        const char one[2] = { kString[i], 0 };
        if (i == v->target) { ru_rect(c, x - 7, STRINGS_Y, 17, 9, RU_LIT); ru_text(c, RU_F5, x, STRINGS_Y + 1, one, RU_DARK); }
        else ru_text(c, RU_F5, x, STRINGS_Y + 1, one, RU_LIT);
    }
}

/* the big letter, sharp and octave beside it; returns its box */
static void draw_note(RuCanvas* c, int midi, int y, int* bx, int* bw)
{
    const char* nm = kName[((midi % 12) + 12) % 12];
    const int w = 5 * NOTE_K, x = 64 - w / 2;
    int o = midi / 12 - 1;
    glyph(c, (unsigned char)nm[0], x, y, NOTE_K);
    if (nm[1]) glyph(c, '#', x + w + 3, y, 1);      /* small, above the octave (MFX B77 and B32) */
    if (o < 0) o = 0;
    if (o > 9) o = 9;
    const char oc[2] = { (char)('0' + o), 0 };
    ru_text(c, RU_F5, x + w + 3, y + 13, oc, RU_LIT);
    *bx = x; *bw = w;
}

void tsc_init(TunerScreen* s)
{
    s->nx = 0.0; s->nv = 0.0; s->tin = 0.0;      /* the needle starts in the middle and falls to its rest */
}

void tsc_body(TunerScreen* s, RuCanvas* c, const TunerView* v, double dt)
{
    int bx = 0, bw = 0;
    const int note_y = v->mode_auto ? NOTE_Y : NOTE_Y + 6;

    if (v->probe != 0) {
        ru_text_c(c, RU_FB, 64, 18, v->probe_text ? v->probe_text : "", RU_LIT);
    } else {
        needle_step(s, v->have_pitch ? (double)v->cents : TSC_REST, dt);
        const int shown = round_cents((float)s->nx);       /* the number follows the needle */

        /* in tune when the core says so AND the needle has got there */
        const int tuned = v->have_pitch && v->in_tune && shown >= -5 && shown <= 5;
        s->tin = tuned ? s->tin + dt : 0.0;

        if (!v->mode_auto) draw_strings(c, v);
        scale(c);
        park_box(c, tuned);

        if (!v->have_pitch) {
            ru_text_c(c, RU_FB, 64, note_y + 5, "- - -", RU_LIT);
            needle(c, s->nx, 1);                 /* at rest: hollow */
        } else {
            draw_note(c, v->note_midi, note_y, &bx, &bw);
            needle(c, s->nx, 0);
            if (tuned) {
                glyph(c, '[', bx - 16, note_y, NOTE_K);
                glyph(c, ']', bx + bw + 12, note_y, NOTE_K);
            } else {
                char t[5];
                /* past half a semitone (a string far from its target) the number
                   means nothing any more: say "far, this way" */
                if (v->cents > 50.0f || v->cents < -50.0f) {
                    t[0] = t[1] = v->cents < 0.0f ? '-' : '+'; t[2] = 0;
                } else cents_str(t, shown);
                if (shown < 0 || v->cents < -50.0f) ru_text(c, RU_FB, 3, note_y + 5, t, RU_LIT);
                else ru_text(c, RU_FB, 124 - ru_width(RU_FB, t) + 1, note_y + 5, t, RU_LIT);
            }
        }
    }
    /* muted: the body framed, the rules of the two bands included */
    if (v->muted) ru_frame(c, 0, TSC_BODY_Y0 - 1, RU_W, TSC_BODY_Y1 - TSC_BODY_Y0 + 3, RU_LIT);
}

void tsc_notice(RuCanvas* c, const TunerView* v)
{
    char msg[24];
    msg[0] = 0;
    if (v->probe != 0) cat(msg, "PROBE", (int)sizeof msg);
    else if (v->hint > 0) hint_words(msg, v, (int)sizeof msg);     /* the foot first, then the change just made */
    else if (v->flash) flash_words(msg, v->flash, (int)sizeof msg);
    else return;
    /* framed twice, like every notice of the board */
    const int w = ru_width(RU_FB, msg) + 12, x = 64 - (w + 1) / 2;
    ru_rect(c, x - 1, MSG_Y - 1, w + 2, MSG_H + 2, RU_DARK);
    ru_frame(c, x, MSG_Y, w, MSG_H, RU_LIT);
    ru_frame(c, x + 2, MSG_Y + 2, w - 4, MSG_H - 4, RU_LIT);
    ru_text_c(c, RU_FB, 64, MSG_Y + 4, msg, RU_LIT);
}

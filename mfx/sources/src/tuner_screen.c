/* tuner_screen.c - see tuner_screen.h. Sending follows TRIO ECRAN: draw the
 * wanted image, compare with what the device has, send only the 8-line bands
 * that changed, narrowed to byte columns, paid for with tokens. */

#include <string.h>
#include "tuner_screen.h"
#include "tsc_font.inc"
#include "stage-fonts.h"      /* the board's fonts: figures, small capitals */

/* ------------------------------------------------------------ drawing -- */

static void px(TunerScreen* s, int x, int y, int ink)
{
    uint8_t* b; uint8_t m;
    if (x < 0 || y < 0 || x >= TSC_W || y >= TSC_H) return;
    b = &s->cur[y * TSC_STRIDE + (x >> 3)];
    m = (uint8_t)(0x80u >> (x & 7));
    if (ink) *b |= m; else *b &= (uint8_t)~m;
}
static void fill(TunerScreen* s, int x, int y, int w, int h, int ink)
{
    int i, j;
    if (w <= 0 || h <= 0 || w > TSC_W || h > TSC_H) return;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) px(s, x + i, y + j, ink);
}
static void frame(TunerScreen* s, int x, int y, int w, int h, int ink)
{
    fill(s, x, y, w, 1, ink); fill(s, x, y + h - 1, w, 1, ink);
    fill(s, x, y, 1, h, ink); fill(s, x + w - 1, y, 1, h, ink);
}

static int slen(const char* t)
{
    int n = 0;
    while (t && t[n] && n < 32) n++;
    return n;
}
static void glyph(TunerScreen* s, int c, int x, int y, int k, int ink)
{
    int r, q;
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c < 32 || c > 95) c = 32;
    for (r = 0; r < 7; r++)
        for (q = 0; q < 5; q++)
            if (TSC_FONT[c - 32][r] & (0x10u >> q)) fill(s, x + q * k, y + r * k, k, k, ink);
}
static void cat(char* d, const char* a, int cap)
{
    int n = slen(d), k = 0;
    while (a[k] && n < cap - 1) d[n++] = a[k++];
    d[n] = 0;
}

/* words in the board's fonts (stage-fonts.h): what is not the big note */
static int fw(const StFont* F, const char* t) { int n = slen(t); return n ? n * F->adv - 1 : 0; }
static void ftext(TunerScreen* s, const StFont* F, const char* t, int x, int y, int ink)
{
    int n = slen(t), i, r, q;
    for (i = 0; i < n; i++, x += F->adv) {
        int c = (unsigned char)t[i];
        const uint8_t* g;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c < 32 || c > 95) c = 32;
        g = F->rows + (c - 32) * F->h;
        for (r = 0; r < F->h; r++)
            for (q = 0; q < 8; q++)
                if (g[r] & (0x80 >> q)) px(s, x + q, y + r, ink);
    }
}
static void fctext(TunerScreen* s, const StFont* F, const char* t, int cx, int y, int ink)
{
    ftext(s, F, t, cx - fw(F, t) / 2, y, ink);
}
static void frtext(TunerScreen* s, const StFont* F, const char* t, int rx, int y, int ink)
{
    ftext(s, F, t, rx - fw(F, t) + 1, y, ink);
}

/* ------------------------------------------------------------ layout ---
   The body of the board's page: rows TSC_BODY_Y0 .. TSC_BODY_Y1. The three
   encoder cells above and the two switch cells below belong to the pedal
   that shows the tuner (MFX draws them). */

static const char* const kName[12] = { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
static const char kString[6] = { 'E', 'A', 'D', 'G', 'B', 'E' };

#define SCALE_Y   47
#define NOTE_Y    13     /* the big letter; six rows lower when the string row is shown */
#define NOTE_K    3
#define STRINGS_Y 10     /* the row E A D G B E, string by string */
#define MSG_Y     22     /* a message: a framed word over the note */
#define MSG_H     18

/* a message, framed twice like every notice of the board */
static void band_banner(TunerScreen* s, const char* msg, int filled)
{
    const int w = fw(&ST_FB, msg) + 12, x = 64 - (w + 1) / 2;
    (void)filled;
    fill(s, x - 1, MSG_Y - 1, w + 2, MSG_H + 2, 0);
    frame(s, x, MSG_Y, w, MSG_H, 1);
    frame(s, x + 2, MSG_Y + 2, w - 4, MSG_H - 4, 1);
    fctext(s, &ST_FB, msg, 64, MSG_Y + 4, 1);
}

static int xpos(double c)
{
    if (c > 50.0) c = 50.0;
    if (c < -50.0) c = -50.0;
    return 64 + (int)(c * 57.0 / 50.0 + (c < 0 ? -0.5 : 0.5));
}

static void scale(TunerScreen* s)
{
    int c;
    fill(s, 6, SCALE_Y, 116, 1, 1);
    for (c = -50; c <= 50; c += 10) {
        const int x = xpos((double)c);
        const int h = c == 0 ? 4 : (c == 50 || c == -50 || c == 20 || c == -20) ? 3 : 1;
        fill(s, x, SCALE_Y - h, 1, 2 * h + 1, 1);
    }
}

/* the parking box: +/-5 cents around the centre tick. The needle glides
   into it; when in tune it fills. A few bytes, so it stays fluid -- the
   whole-screen inversion of BUILD2 cost 1024 bytes and came in bands. */
#define BOX_X0 56
#define BOX_X1 72
#define BOX_Y0 42
#define BOX_Y1 51
static void park_box(TunerScreen* s, int filled)
{
    if (filled) fill(s, BOX_X0, BOX_Y0, BOX_X1 - BOX_X0 + 1, BOX_Y1 - BOX_Y0 + 1, 1);
    else {   /* empty and clean: no scale line or tick running through it */
        fill(s, BOX_X0, BOX_Y0, BOX_X1 - BOX_X0 + 1, BOX_Y1 - BOX_Y0 + 1, 0);
        frame(s, BOX_X0, BOX_Y0, BOX_X1 - BOX_X0 + 1, BOX_Y1 - BOX_Y0 + 1, 1);
    }
}

static void needle(TunerScreen* s, double c, int hollow)
{
    const int x = xpos(c);
    fill(s, x - 1, SCALE_Y - 6, 3, 11, 1);
    if (hollow) fill(s, x, SCALE_Y - 5, 1, 9, 0);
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
static void draw_strings(TunerScreen* s, const TunerView* v)
{
    int i;
    for (i = 0; i < 6; i++) {
        const int x = 11 + i * 21;
        char one[2];
        one[0] = kString[i]; one[1] = 0;
        if (i == v->target) { fill(s, x - 7, STRINGS_Y, 17, 9, 1); ftext(s, &ST_F5, one, x, STRINGS_Y + 1, 0); }
        else ftext(s, &ST_F5, one, x, STRINGS_Y + 1, 1);
    }
}

/* the big letter, sharp and octave beside it; returns its box */
static void draw_note(TunerScreen* s, int midi, int y, int* bx, int* bw)
{
    const char* nm = kName[((midi % 12) + 12) % 12];
    const int w = 5 * NOTE_K, x = 64 - w / 2;
    char oc[3];
    int o = midi / 12 - 1;
    glyph(s, (unsigned char)nm[0], x, y, NOTE_K, 1);
    if (nm[1]) glyph(s, '#', x + w + 2, y, 2, 1);
    if (o < 0) o = 0;
    if (o > 9) o = 9;
    oc[0] = (char)('0' + o); oc[1] = 0;
    ftext(s, &ST_F5, oc, x + w + 3, y + 13, 1);
    *bx = x; *bw = w;
}

void tsc_render(TunerScreen* s, const TunerView* v, double dt)
{
    char msg[24];
    int bx = 0, bw = 0, tuned, shown;
    const int note_y = v->mode_auto ? NOTE_Y : NOTE_Y + 6;

    memset(s->cur, 0, TSC_BYTES);

    if (v->probe != 0) {
        fctext(s, &ST_FB, v->probe_text ? v->probe_text : "", 64, 18, 1);
        band_banner(s, "PROBE", 0);
        if (v->muted) frame(s, 0, TSC_BODY_Y0 - 1, TSC_W, TSC_BODY_Y1 - TSC_BODY_Y0 + 3, 1);
        return;
    }

    needle_step(s, v->have_pitch ? (double)v->cents : TSC_REST, dt);
    shown = round_cents((float)s->nx);       /* the number follows the needle */

    /* in tune when the core says so AND the needle has got there */
    tuned = v->have_pitch && v->in_tune && shown >= -5 && shown <= 5;
    s->tin = tuned ? s->tin + dt : 0.0;

    if (!v->mode_auto) draw_strings(s, v);
    scale(s);
    park_box(s, tuned);

    if (!v->have_pitch) {
        needle(s, s->nx, 1);                 /* at rest: hollow */
    } else {
        draw_note(s, v->note_midi, note_y, &bx, &bw);
        needle(s, s->nx, 0);
        if (tuned) {
            glyph(s, '[', bx - 16, note_y, NOTE_K, 1);
            glyph(s, ']', bx + bw + 12, note_y, NOTE_K, 1);
        } else {
            char c[5];
            /* past half a semitone (a string far from its target) the number
               means nothing any more: say "far, this way" */
            if (v->cents > 50.0f || v->cents < -50.0f) {
                c[0] = c[1] = v->cents < 0.0f ? '-' : '+'; c[2] = 0;
            } else cents_str(c, shown);
            if (shown < 0 || v->cents < -50.0f) ftext(s, &ST_FB, c, 3, note_y + 5, 1);
            else frtext(s, &ST_FB, c, 124, note_y + 5, 1);
        }
    }

    /* the foot first, then the change just made */
    if (v->hint > 0) {
        hint_words(msg, v, (int)sizeof msg);
        band_banner(s, msg, v->hint != 3);
    } else if (v->flash) {
        flash_words(msg, v->flash, (int)sizeof msg);
        band_banner(s, msg, 1);
    }

    /* muted: the body framed, rules of the two bands included */
    if (v->muted) frame(s, 0, TSC_BODY_Y0 - 1, TSC_W, TSC_BODY_Y1 - TSC_BODY_Y0 + 3, 1);
}

/* ------------------------------------------------------------ sending -- */

static void flush(TunerScreen* s, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = (int)(s->h + 7) / 8, i;
    uint8_t buf[8 * TSC_STRIDE];
    if (nb > TSC_H / 8) nb = TSC_H / 8;
    for (i = 0; i < nb; i++) {
        int band = (s->band0 + i) % nb;
        int y0 = band * 8, y1 = y0 + 8, y, c, c0 = TSC_STRIDE, c1 = -1;
        int bwid = ((int)s->w + 7) / 8, stride, cost, width;
        if (y1 > (int)s->h) y1 = (int)s->h;
        if (bwid > TSC_STRIDE) bwid = TSC_STRIDE;
        if (mandatory) { c0 = 0; c1 = bwid - 1; }
        else for (y = y0; y < y1; y++)
            for (c = 0; c < bwid; c++)
                if (s->cur[y * TSC_STRIDE + c] != s->dev[y * TSC_STRIDE + c]) {
                    if (c < c0) c0 = c;
                    if (c > c1) c1 = c;
                }
        if (c1 < 0) continue;
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (double)cost > s->tokens) {
            s->band0 = band;          /* owed: start here next time */
            s->skipped++;
            return;
        }
        s->tokens -= (double)cost;
        if (s->tokens < 0.0) s->tokens = 0.0;
        for (y = y0; y < y1; y++)
            memcpy(buf + (y - y0) * stride, s->cur + y * TSC_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)s->w) width = (int)s->w - c0 * 8;
        s->draw->draw_bitmap(s->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0,
                             (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (y = y0; y < y1; y++)
            memcpy(s->dev + y * TSC_STRIDE + c0, s->cur + y * TSC_STRIDE + c0, (size_t)stride);
        s->sends++;
        s->bytes += (uint32_t)cost;
    }
    s->band0 = 0;
}

void tsc_init(TunerScreen* s, const ALABS_HMI_WidgetDraw* draw)
{
    memset(s, 0, sizeof(*s));
    s->draw = draw;
    s->tokens = TSC_BUCKET;
    s->nx = TSC_REST;
}

int tsc_visible(const TunerScreen* s)
{
    return s->draw && __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE) != NULL;
}

void tsc_tick(TunerScreen* s, const TunerView* v, double dt)
{
    ALABS_HMI_Widget wh;
    if (!s->draw) return;
    wh = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (!wh) { s->last = NULL; return; }
    if (wh != s->last) {          /* a new showing: everything is owed */
        s->last = wh;
        s->w = s->pw; s->h = s->ph;
        memset(s->dev, 0, TSC_BYTES);
        s->virgin = 1;
        s->band0 = 0;
    }
    s->tokens += dt * TSC_RATE_BPS;
    if (s->tokens > TSC_BUCKET) s->tokens = TSC_BUCKET;
    s->since += dt;
    if (s->since < TSC_PERIOD_S && !s->virgin) return;
    tsc_render(s, v, s->since);
    s->since = 0.0;
    s->frames++;
    flush(s, wh, s->virgin);
    s->virgin = 0;
}

/* non real-time thread: the handle is published LAST */
void tsc_shown(TunerScreen* s, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area)
{
    uint16_t w = TSC_W, h = TSC_H;
    if (!wh) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) {
        w = area->width; h = area->height;
    }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > TSC_W) w = TSC_W;
    if (h > TSC_H) h = TSC_H;
    s->pw = w; s->ph = h;
    __atomic_store_n(&s->handle, wh, __ATOMIC_RELEASE);
}

void tsc_hidden(TunerScreen* s, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&s->handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
}

/* tuner_screen.c - see tuner_screen.h. Sending follows TRIO ECRAN: draw the
 * wanted image, compare with what the device has, send only the 8-line bands
 * that changed, narrowed to byte columns, paid for with tokens. */

#include <string.h>
#include "tuner_screen.h"
#include "tsc_font.inc"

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
static int textw(const char* t, int k) { int n = slen(t); return n ? n * 6 * k - k : 0; }
static void text(TunerScreen* s, const char* t, int x, int y, int k, int ink)
{
    int n = slen(t), i;
    for (i = 0; i < n; i++) glyph(s, (unsigned char)t[i], x + i * 6 * k, y, k, ink);
}
static void ctext(TunerScreen* s, const char* t, int cx, int y, int k, int ink)
{
    text(s, t, cx - textw(t, k) / 2, y, k, ink);
}
static void rtext(TunerScreen* s, const char* t, int rx, int y, int k, int ink)
{
    text(s, t, rx - textw(t, k) + 1, y, k, ink);
}
static void badge(TunerScreen* s, const char* t, int cx, int y)
{
    int w = textw(t, 1) + 4, x = cx - w / 2;
    fill(s, x, y - 1, w, 9, 1);
    text(s, t, x + 2, y, 1, 0);
}
static void cat(char* d, const char* a, int cap)
{
    int n = slen(d), k = 0;
    while (a[k] && n < cap - 1) d[n++] = a[k++];
    d[n] = 0;
}

/* ------------------------------------------------------------ layout --- */

static const char* const kName[12] = { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
static const char kString[6] = { 'E', 'A', 'D', 'G', 'B', 'E' };

#define BAND_Y0   46     /* messages sit over the scale while they last */
#define BAND_H    12
#define BAND_TXT  49
#define SCALE_Y   53
#define NOTE_Y    14
#define NOTE_K    4

/* a message: filled = an action, outlined = nothing will happen */
static void band_banner(TunerScreen* s, const char* msg, int filled)
{
    fill(s, 1, BAND_Y0 - 3, TSC_W - 2, TSC_H - 1 - (BAND_Y0 - 3), 0);  /* the needle too, not the mute frame */
    if (filled) {
        fill(s, 3, BAND_Y0, 122, BAND_H, 1);
        ctext(s, msg, 64, BAND_TXT, 1, 0);
    } else {
        frame(s, 3, BAND_Y0, 122, BAND_H, 1);
        ctext(s, msg, 64, BAND_TXT, 1, 1);
    }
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
        const int h = c == 0 ? 6 : (c == 50 || c == -50 || c == 20 || c == -20) ? 3 : 1;
        fill(s, x, SCALE_Y - h, 1, 2 * h + 1, 1);
    }
}

/* the parking box: +/-5 cents around the centre tick. The needle glides
   into it; when in tune it fills. A few bytes, so it stays fluid -- the
   whole-screen inversion of BUILD2 cost 1024 bytes and came in bands. */
#define BOX_X0 56
#define BOX_X1 72
#define BOX_Y0 47
#define BOX_Y1 59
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
    fill(s, x - 1, SCALE_Y - 9, 3, 19, 1);
    if (hollow) fill(s, x, SCALE_Y - 8, 1, 17, 0);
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
    if (!strcmp(f, "MUTE"))       cat(out, "SON COUPE", cap);
    else if (!strcmp(f, "SOUND")) cat(out, "LE SON PASSE", cap);
    else if (!strcmp(f, "AUTO"))  cat(out, "MODE AUTO", cap);
    else if (!strcmp(f, "POLY"))  cat(out, "MODE 6 CORDES", cap);
    else if (!strcmp(f, "LATCH")) cat(out, "MODE BASCULE", cap);
    else if (!strncmp(f, "STR ", 4)) { cat(out, "CORDE ", cap); cat(out, f + 4, cap); }
    else cat(out, f, cap);
}

static void hint_words(char* out, const TunerView* v, int cap)
{
    char one[2];
    out[0] = 0;
    cat(out, "LACHE: ", cap);
    switch (v->hint) {
    case 1:
        one[0] = kString[(v->target + 1) % 6]; one[1] = 0;
        cat(out, "CORDE ", cap); cat(out, one, cap);
        break;
    case 2: cat(out, v->mode_poly ? "MODE AUTO" : v->mode_auto ? "MODE CORDES" : "MODE 6 CORDES", cap); break;
    default: cat(out, "RIEN", cap); break;
    }
}

static void draw_top(TunerScreen* s, const TunerView* v)
{
    if (v->mode_auto) {
        text(s, "AUTO", 3, 3, 1, 1);
        rtext(s, v->source == 0 ? "IN 1" : v->source == 1 ? "IN 2" : "BOTH", 124, 3, 1, 1);
        if (v->muted) badge(s, "MUTE", 64, 3);
    } else {
        int i;
        for (i = 0; i < 6; i++) {
            const int x = 5 + i * 20;
            if (i == v->target) { fill(s, x, 1, 16, 11, 1); glyph(s, kString[i], x + 6, 3, 1, 0); }
            else glyph(s, kString[i], x + 6, 3, 1, 1);
        }
    }
}

/* the big letter, sharp and octave beside it; returns its box */
static void draw_note(TunerScreen* s, int midi, int* bx, int* bw)
{
    const char* nm = kName[((midi % 12) + 12) % 12];
    const int w = 5 * NOTE_K, x = 64 - w / 2;
    char oc[3];
    int o = midi / 12 - 1;
    glyph(s, (unsigned char)nm[0], x, NOTE_Y, NOTE_K, 1);
    if (nm[1]) glyph(s, '#', x + w + 2, NOTE_Y, 2, 1);
    if (o < 0) o = 0;
    if (o > 9) o = 9;
    oc[0] = (char)('0' + o); oc[1] = 0;
    text(s, oc, x + w + 2, NOTE_Y + 7 * NOTE_K - 7, 1, 1);
    *bx = x; *bw = w;
}

/* ---- six strings at once: one bar per string around a centre line ---- */
#define P6_Y     37      /* the centre line: in tune */
#define P6_HALF  22      /* pixels for 50 cents */

static void spring6(double* x, double* vel, double target, double dt)
{
    const double w = 2.0 * 3.14159265358979 * TSC_NEEDLE_HZ;
    int n = (int)(dt / 0.002) + 1, i;
    double h;
    if (n > 200) n = 200;
    h = dt / (double)n;
    for (i = 0; i < n; i++) {
        const double a = w * w * (target - *x) - 2.0 * TSC_NEEDLE_ZETA * w * *vel;
        *vel += a * h;
        *x += *vel * h;
    }
    if (*x > 60.0) { *x = 60.0; *vel = 0.0; }
    if (*x < -60.0) { *x = -60.0; *vel = 0.0; }
}

static void draw_poly(TunerScreen* s, const TunerView* v, double dt)
{
    int k;
    fill(s, 3, P6_Y, 122, 1, 1);
    for (k = 0; k < 6; k++) {
        const int cx = 13 + k * 20;
        double c;
        int h;
        spring6(&s->px6[k], &s->pv6[k], v->poly_have[k] ? (double)v->poly_cents[k] : 0.0, dt);
        c = s->px6[k];
        if (c > 50.0) c = 50.0;
        if (c < -50.0) c = -50.0;
        h = (int)(c * P6_HALF / 50.0 + (c < 0 ? -0.5 : 0.5));

        glyph(s, kString[k], cx - 2, 3, 1, 1);
        fill(s, cx - 6, P6_Y - 3, 13, 7, 0);
        if (!v->poly_have[k]) {                  /* not heard: a dash */
            fill(s, cx - 3, P6_Y, 7, 1, 1);
            continue;
        }
        if (v->poly_ok[k] && h >= -3 && h <= 3) {
            fill(s, cx - 6, P6_Y - 3, 13, 7, 1); /* parked: the box fills */
        } else {
            frame(s, cx - 6, P6_Y - 3, 13, 7, 1);
            if (h > 0)  fill(s, cx - 3, P6_Y - 3 - h, 7, h, 1);       /* sharp: up */
            if (h < 0)  fill(s, cx - 3, P6_Y + 4, 7, -h, 1);          /* flat: down */
        }
    }
}

void tsc_render(TunerScreen* s, const TunerView* v, double dt)
{
    char msg[24];
    int bx = 0, bw = 0, tuned, shown;

    memset(s->cur, 0, TSC_BYTES);

    if (v->probe != 0) {
        text(s, "SONDE", 3, 3, 1, 1);
        ctext(s, v->probe_text ? v->probe_text : "", 64, 22, 2, 1);
        frame(s, 3, BAND_Y0, 122, BAND_H, 1);
        ctext(s, "PROBE", 64, BAND_TXT, 1, 1);
        if (v->muted) frame(s, 0, 0, TSC_W, TSC_H, 1);
        return;
    }

    if (v->poly_show) {
        draw_poly(s, v, dt);
        s->nx = TSC_REST; s->nv = 0.0; s->tin = 0.0;
        if (v->hint > 0) {
            hint_words(msg, v, (int)sizeof msg);
            band_banner(s, msg, v->hint != 3);
        } else if (v->flash) {
            flash_words(msg, v->flash, (int)sizeof msg);
            band_banner(s, msg, 1);
        }
        if (v->muted) frame(s, 0, 0, TSC_W, TSC_H, 1);
        return;
    }

    needle_step(s, v->have_pitch ? (double)v->cents : TSC_REST, dt);
    shown = round_cents((float)s->nx);       /* the number follows the needle */

    /* in tune when the core says so AND the needle has got there */
    tuned = v->have_pitch && v->in_tune && shown >= -5 && shown <= 5;
    s->tin = tuned ? s->tin + dt : 0.0;

    draw_top(s, v);
    scale(s);
    park_box(s, tuned);

    if (!v->have_pitch) {
        ctext(s, "---", 64, 22, 3, 1);
        needle(s, s->nx, 1);                 /* at rest: hollow */
    } else {
        draw_note(s, v->note_midi, &bx, &bw);
        needle(s, s->nx, 0);
        if (tuned) {
            glyph(s, '[', bx - 21, NOTE_Y, NOTE_K, 1);
            glyph(s, ']', bx + bw + 10, NOTE_Y, NOTE_K, 1);
        } else {
            char c[5];
            /* past half a semitone (a string far from its target) the number
               means nothing any more: say "far, this way" */
            if (v->cents > 50.0f || v->cents < -50.0f) {
                c[0] = c[1] = v->cents < 0.0f ? '-' : '+'; c[2] = 0;
            } else cents_str(c, shown);
            if (shown < 0 || v->cents < -50.0f) text(s, c, 3, 23, 2, 1);
            else rtext(s, c, 124, 23, 2, 1);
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

    if (v->muted) frame(s, 0, 0, TSC_W, TSC_H, 1);
}

/* ------------------------------------------------------------ strip ---- */
/* The top-only widget (three columns above the knobs). The size is the
 * device's business, so everything is placed from s->w and s->h: note on
 * the left, cents on the right, the needle with its parking box along the
 * bottom. A strum brings six small bars, as on the full screen. No
 * banners here: the footswitch line below still belongs to the firmware. */

static int sx(const TunerScreen* s, double c)
{
    const int half = ((int)s->w - 14) / 2;
    if (c > 50.0) c = 50.0;
    if (c < -50.0) c = -50.0;
    return (int)s->w / 2 + (int)(c * half / 50.0 + (c < 0 ? -0.5 : 0.5));
}

void tsc_render_strip(TunerScreen* s, const TunerView* v, double dt)
{
    const int W = (int)s->w, H = (int)s->h, cx = W / 2;
    int k;

    memset(s->cur, 0, TSC_BYTES);
    if (W < 48 || H < 20) return;

    if (v->poly_show) {
        /* the device draws a border around the area and its bottom line
           runs a few rows inside it: stay clear (photo of 2026-11-14) */
        const int Hu = H - 5;
        const int top = 9, mid = top + (Hu - top) / 2, half = (Hu - top) / 2 - 1, col = W / 6;
        s->nx = TSC_REST; s->nv = 0.0;
        fill(s, 1, mid, W - 2, 1, 1);
        for (k = 0; k < 6; k++) {
            const int x = col / 2 + k * col;
            double c;
            int h;
            spring6(&s->px6[k], &s->pv6[k], v->poly_have[k] ? (double)v->poly_cents[k] : 0.0, dt);
            c = s->px6[k];
            if (c > 50.0) c = 50.0;
            if (c < -50.0) c = -50.0;
            h = (int)(c * (half - 2) / 50.0 + (c < 0 ? -0.5 : 0.5));
            glyph(s, kString[k], x - 2, 1, 1, 1);
            fill(s, x - 5, mid - 2, 11, 5, 0);
            if (!v->poly_have[k]) { fill(s, x - 2, mid, 5, 1, 1); continue; }
            if (v->poly_ok[k] && h >= -2 && h <= 2) fill(s, x - 5, mid - 2, 11, 5, 1);
            else {
                frame(s, x - 5, mid - 2, 11, 5, 1);
                if (h > 0) fill(s, x - 2, mid - 2 - h, 5, h, 1);
                if (h < 0) fill(s, x - 2, mid + 3, 5, -h, 1);
            }
        }
        if (v->muted) fill(s, W - 4, 1, 3, 3, 1);       /* a dot: the sound is cut */
        if (v->flash) {
            char msg[24];
            const int by = (H - 5) / 2 - 7;
            flash_words(msg, v->flash, (int)sizeof msg);
            fill(s, 0, by - 1, W, 17, 0);
            fill(s, 2, by, W - 4, 15, 1);
            ctext(s, msg, cx, by + 4, 1, 0);
        }
        return;
    }

    {
        const int big = (H >= 34);
        const int Hu = H - 5;                          /* rows we may use */
        const int ny = big ? 2 : 0;
        const int look = v->look;
        const char* nm = kName[((v->note_midi % 12) + 12) % 12];
        char oc[2], cs[5], tag[6];
        int shown, tuned, flat, far, o = v->note_midi / 12 - 1;

        needle_step(s, v->have_pitch ? (double)v->cents : TSC_REST, dt);
        shown = round_cents((float)s->nx);
        tuned = v->have_pitch && v->in_tune && shown >= -5 && shown <= 5;
        far   = v->have_pitch && (v->cents > 50.0f || v->cents < -50.0f);
        flat  = v->have_pitch && (shown < 0 || v->cents < -50.0f);
        if (o < 0) o = 0;
        if (o > 9) o = 9;
        oc[0] = (char)('0' + o); oc[1] = 0;
        if (far) { cs[0] = cs[1] = v->cents < 0.0f ? '-' : '+'; cs[2] = 0; }
        else cents_str(cs, shown);

        /* the mode, always: AUTO, or the string aimed at */
        tag[0] = 0;
        if (v->mode_auto) cat(tag, "AUTO", (int)sizeof tag);
        else { char t2[2]; t2[0] = kString[v->target % 6]; t2[1] = 0; cat(tag, "C:", (int)sizeof tag); cat(tag, t2, (int)sizeof tag); }

        if (look == 3 && v->have_pitch) {
            /* NUMBERS: the cents, big; the note beside them */
            const int k = big ? 3 : 2;
            char nn[4]; nn[0] = nm[0]; nn[1] = nm[1] ? '#' : oc[0]; nn[2] = nm[1] ? oc[0] : 0; nn[3] = 0;
            if (tuned) ctext(s, "[0]", cx, ny, k, 1);
            else ctext(s, cs, cx, ny, k, 1);
            ctext(s, nn, cx, ny + 7 * k + 2, 1, 1);
        } else if ((look == 0 || look == 4) && v->have_pitch) {
            /* ARROWS / NOTE ONLY: a big note, chevrons on the side of the error
               (one only for NOTE ONLY), brackets when right */
            const int k = big ? 3 : 2, lw = 5 * k, lx = cx - lw / 2;
            const int ac = shown < 0 ? -shown : shown;
            int n = far ? 3 : ac > 30 ? 3 : ac > 12 ? 2 : 1, i;
            if (look == 4) n = 1;
            glyph(s, (unsigned char)nm[0], lx, ny, k, 1);
            if (nm[1]) glyph(s, '#', lx + lw + 2, ny, 1, 1);
            text(s, oc, lx + lw + 2, ny + 7 * k - 7, 1, 1);
            if (tuned) {
                glyph(s, '[', lx - 6 * k, ny, k, 1);
                glyph(s, ']', lx + lw + 9, ny, k, 1);
            } else for (i = 0; i < n; i++) {
                if (flat) glyph(s, '>', lx - 14 - 12 - i * 12, ny + (7 * k - 14) / 2, 2, 1);   /* too low: go up */
                else      glyph(s, '<', lx + lw + 14 + i * 12, ny + (7 * k - 14) / 2, 2, 1);
            }
            if (look == 0 && !tuned) ctext(s, cs, cx, ny + 7 * k + 2, 1, 1);
        } else {
            /* NEEDLE (and STROBE): note on top, the measure along the bottom */
            const int nh = big ? 7 : 5;
            const int sy = Hu - nh;
            const int nk = 2, lw = 5 * nk, lx = cx - lw / 2;
            if (look == 2) {
                /* the stripes run towards the error, slower as it shrinks,
                   and stand still when the note is right */
                int x, y;
                if (v->have_pitch && !tuned) {
                    double sp = (double)(shown < 0 ? -shown : shown) * 1.2;
                    if (far || sp > 48.0) sp = 48.0;
                    if (sp < 3.0) sp = 3.0;
                    s->phase += (flat ? 1.0 : -1.0) * sp * dt;
                    while (s->phase >= 12.0) s->phase -= 12.0;
                    while (s->phase < 0.0) s->phase += 12.0;
                }
                frame(s, 3, sy - nh, W - 6, 2 * nh + 1, 1);
                if (v->have_pitch)
                    for (y = sy - nh + 2; y <= sy + nh - 2; y++)
                        for (x = 5; x < W - 5; x++) {
                            const int q = tuned ? (x - 5) : (x + (y - sy) + (int)s->phase);
                            if ((((q % 12) + 12) % 12) < 6) px(s, x, y, 1);
                        }
            } else {
                int c;
                fill(s, 6, sy, W - 12, 1, 1);
                for (c = -50; c <= 50; c += 10) {
                    const int x = sx(s, (double)c);
                    const int t = (c == 0) ? 4 : (c == 50 || c == -50) ? 2 : 1;
                    fill(s, x, sy - t, 1, 2 * t + 1, 1);
                }
                {
                    const int x0 = sx(s, -5.0) - 1, x1 = sx(s, 5.0) + 1, bh = nh - 2;
                    if (tuned) fill(s, x0, sy - bh, x1 - x0 + 1, 2 * bh + 1, 1);
                    else { fill(s, x0, sy - bh, x1 - x0 + 1, 2 * bh + 1, 0); frame(s, x0, sy - bh, x1 - x0 + 1, 2 * bh + 1, 1); }
                }
                fill(s, sx(s, s->nx) - 1, sy - nh, 3, 2 * nh + 1, 1);
                if (!v->have_pitch) fill(s, sx(s, s->nx), sy - nh + 1, 1, 2 * nh - 1, 0);
            }
            if (v->have_pitch) {
                glyph(s, (unsigned char)nm[0], lx, ny, nk, 1);
                if (nm[1]) glyph(s, '#', lx + lw + 2, ny, 1, 1);
                text(s, oc, lx + lw + 2, ny + 7 * nk - 7, 1, 1);
                if (tuned) {
                    glyph(s, '[', lx - 6 * nk, ny, nk, 1);
                    glyph(s, ']', lx + lw + 9, ny, nk, 1);
                } else if (flat) text(s, cs, 3, ny, 2, 1);
                else rtext(s, cs, W - 4, ny, 2, 1);
            }
        }
        if (!v->have_pitch) {
            if (v->mode_auto) ctext(s, "---", cx, ny + 1, 2, 1);
            else { char t2[2]; t2[0] = kString[v->target % 6]; t2[1] = 0; ctext(s, t2, cx, ny, 2, 1); }
        }

        /* the corner the reading leaves free: the mode, and MUTE under it */
        {
            if (look == 1 || look == 2) {
                const int right = v->have_pitch && !tuned && flat;   /* flat: cents sit left, tags go right */
                if (right) rtext(s, tag, W - 4, ny, 1, 1); else text(s, tag, 3, ny, 1, 1);
                if (v->muted) badge(s, "MUTE", right ? W - 16 : 15, ny + 9);
            } else {
                /* the big looks keep the top for the note: tags go to the bottom corners */
                text(s, tag, 3, Hu - 8, 1, 1);
                if (v->muted) badge(s, "MUTE", W - 16, Hu - 8);
            }
        }
    }

    /* a knob or the foot just changed something: say it across the strip.
       Right after the widget appears, the build names itself instead. */
    if (s->intro > 0.0) s->intro -= dt;
    if (v->flash || s->intro > 0.0) {
        char msg[24];
        const int by = (H - 5) / 2 - 7;
        if (v->flash) flash_words(msg, v->flash, (int)sizeof msg);
        else { msg[0] = 0; cat(msg, TSC_BUILD_WORDS, (int)sizeof msg); }
        fill(s, 0, by - 1, W, 17, 0);
        fill(s, 2, by, W - 4, 15, 1);
        ctext(s, msg, cx, by + 4, 1, 0);
    }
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
        s->intro = 2.0;
    }
    s->tokens += dt * TSC_RATE_BPS;
    if (s->tokens > TSC_BUCKET) s->tokens = TSC_BUCKET;
    s->since += dt;
    if (s->since < TSC_PERIOD_S && !s->virgin) return;
    if (s->strip) tsc_render_strip(s, v, s->since);
    else tsc_render(s, v, s->since);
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

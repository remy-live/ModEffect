/* tuner_screen.c - see tuner_screen.h. Sending follows TRIO ECRAN: draw the
 * wanted image, compare with what the device has, send only the 8-line bands
 * that changed, narrowed to byte columns, paid for with tokens - the whole
 * picture or nothing. The whole page is drawn with the board's kit (remy-ui.h,
 * stage-kit.h); the big letters and the strip keep this file's own 5 x 7 font. */

#include <string.h>
#include "tuner_screen.h"
#include "remy-ui.h"
#include "stage-kit.h"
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

static int xpos(double c)
{
    if (c > 50.0) c = 50.0;
    if (c < -50.0) c = -50.0;
    return 64 + (int)(c * 57.0 / 50.0 + (c < 0 ? -0.5 : 0.5));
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
    else if (!strcmp(f, "POLY"))  cat(out, "MODE 6 STRINGS", cap);
    else if (!strcmp(f, "LATCH")) cat(out, "MODE LATCH", cap);
    else if (!strncmp(f, "L ", 2))   { cat(out, "LOOK ", cap); cat(out, f + 2, cap); }
    else if (!strncmp(f, "STR ", 4)) { cat(out, "STRING ", cap); cat(out, f + 4, cap); }
    else cat(out, f, cap);
}

/* what letting go now will do, for the foot's cell */
static void hint_words(char* out, const TunerView* v, int cap)
{
    char one[2];
    out[0] = 0;
    switch (v->hint) {
    case 1:
        one[0] = kString[(v->target + 1) % 6]; one[1] = 0;
        cat(out, "STRING ", cap); cat(out, one, cap);
        break;
    case 2:  cat(out, v->mode_poly ? "AUTO" : v->mode_auto ? "STRING" : "6 STR", cap); break;
    default: cat(out, "NOTHING", cap); break;
    }
}

/* ---- six strings at once: one bar per string around a centre line ---- */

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

/* ------------------------------------------------------- the whole page --- */
/* BUILD15, the board's page: three cells on top (the sound, the look, the mode), two at the bottom (the
 * source, what holding the foot will do), and between them the reading, in the look chosen - the same five
 * looks as the strip. */

#define PG_TOP    13     /* the reading starts here in AUTO ... */
#define PG_TOP_S  19     /* ... and here under the row of strings */
#define PG_SCALE  47
#define PG_STROBE 46

static void pg_scale(TunerScreen* s)
{
    int c;
    fill(s, 6, PG_SCALE, 116, 1, 1);
    for (c = -50; c <= 50; c += 10) {
        const int x = xpos((double)c);
        const int h = c == 0 ? 5 : (c == 50 || c == -50 || c == 20 || c == -20) ? 3 : 1;
        fill(s, x, PG_SCALE - h, 1, 2 * h + 1, 1);
    }
}

static void pg_strings(RuCanvas* c, int target)
{
    int i;
    for (i = 0; i < 6; i++) {
        char t[2];
        const int x = 11 + i * 21;
        t[0] = kString[i]; t[1] = 0;
        if (i == target) ru_rect(c, x - 7, 10, 17, 9, RU_LIT);
        ru_text(c, RU_F5, x, 11, t, i == target ? RU_DARK : RU_LIT);
    }
}

/* six strings at once: a dashed line is "in tune", each string a box on it and a bar for how far it is */
#define PG6_Y     33
#define PG6_HALF  10
static void pg_poly(TunerScreen* s, RuCanvas* cv, const TunerView* v, double dt)
{
    int k, x;
    for (x = 3; x < 125; x++) if (x % 10 < 7) px(s, x, PG6_Y, 1);
    for (k = 0; k < 6; k++) {
        const int cx = 13 + k * 20;
        char t[2];
        double c;
        int h;
        spring6(&s->px6[k], &s->pv6[k], v->poly_have[k] ? (double)v->poly_cents[k] : 0.0, dt);
        c = s->px6[k];
        if (c > 50.0) c = 50.0;
        if (c < -50.0) c = -50.0;
        h = (int)(c * PG6_HALF / 50.0 + (c < 0 ? -0.5 : 0.5));
        t[0] = kString[k]; t[1] = 0;
        ru_text(cv, RU_F5, cx - 2, 12, t, RU_LIT);
        if (!v->poly_have[k]) continue;
        fill(s, cx - 6, PG6_Y - 3, 13, 7, 0);
        if (v->poly_ok[k] && h >= -1 && h <= 1) {            /* parked: the box fills */
            fill(s, cx - 6, PG6_Y - 3, 13, 7, 1);
        } else {
            frame(s, cx - 6, PG6_Y - 3, 13, 7, 1);
            if (h > 0)  fill(s, cx - 3, PG6_Y - 3 - h, 7, h, 1);
            if (h < 0)  fill(s, cx - 3, PG6_Y + 4, 7, -h, 1);
        }
    }
}

/* the sound is cut: the reading stands between two walls */
static void pg_walls(RuCanvas* cv)
{
    ru_rect(cv, 0, 10, 1, 42, RU_LIT);
    ru_rect(cv, 127, 10, 1, 42, RU_LIT);
}

/* the page's name on its tab, a second after the page appears or the name changes */
static void pg_tag(TunerScreen* s, RuCanvas* cv, double dt)
{
    if (__atomic_exchange_n(&s->tag.fresh, 0, __ATOMIC_ACQ_REL)) s->tag.t = 1.0;
    if (!s->tag.show || !s->tag.name[0]) s->tag.t = 0.0;
    if (!(s->tag.t > 0.0)) return;
    sk_name_tag(cv, s->tag.name);
    s->tag.t -= dt;
}

void tsc_render(TunerScreen* s, const TunerView* v, double dt)
{
    static const char* const kLook[5] = { "ARROWS", "NEEDLE", "STROBE", "NUMBERS", "NOTE" };
    RuCanvas cv;
    char mode[16], hold[24], msg[24];
    const char* top[3];
    int lit[3] = { 0, 0, 0 };
    const int look = (v->look >= 0 && v->look <= 4) ? v->look : 1;
    const int ny = v->mode_auto ? PG_TOP : PG_TOP_S;          /* the needle and the strobe */
    const int by = v->mode_auto ? PG_TOP : PG_TOP_S + 1;      /* the looks that are all letters sit a row lower */

    ru_begin(&cv, s->cur, NULL);

    if (v->probe != 0) {
        top[0] = "PROBE"; top[1] = ""; top[2] = ""; lit[0] = 1;
        sk_top(&cv, top, lit);
        ru_text_c(&cv, RU_FB, 64, 24, v->probe_text ? v->probe_text : "", RU_LIT);
        sk_bottom(&cv, "PROBE", "", 0, 0);
        if (v->muted) pg_walls(&cv);
        pg_tag(s, &cv, dt);
        return;
    }

    mode[0] = 0;
    if (v->mode_poly) cat(mode, "6 STRINGS", (int)sizeof mode);
    else if (v->mode_auto) cat(mode, "AUTO", (int)sizeof mode);
    else { char t[2]; t[0] = kString[((v->target % 6) + 6) % 6]; t[1] = 0; cat(mode, "STRING ", (int)sizeof mode); cat(mode, t, (int)sizeof mode); }
    top[0] = v->muted ? "MUTE" : "SOUND"; top[1] = kLook[look]; top[2] = mode;
    lit[0] = v->muted;
    sk_top(&cv, top, lit);

    if (!v->poly_show) {
        const char* nm = kName[((v->note_midi % 12) + 12) % 12];
        char oc[2], cs[5];
        int shown, tuned, flat, far, o = v->note_midi / 12 - 1;

        needle_step(s, v->have_pitch ? (double)v->cents : TSC_REST, dt);
        shown = round_cents((float)s->nx);
        tuned = v->have_pitch && v->in_tune && shown >= -5 && shown <= 5;
        s->tin = tuned ? s->tin + dt : 0.0;
        far   = v->have_pitch && (v->cents > 50.0f || v->cents < -50.0f);
        flat  = v->have_pitch && (shown < 0 || v->cents < -50.0f);
        if (o < 0) o = 0;
        if (o > 9) o = 9;
        oc[0] = (char)('0' + o); oc[1] = 0;
        if (far) { cs[0] = cs[1] = v->cents < 0.0f ? '-' : '+'; cs[2] = 0; }
        else cents_str(cs, shown);

        if (!v->mode_auto) pg_strings(&cv, v->target);

        if (look == 3 && v->have_pitch) {
            char nn[4]; nn[0] = nm[0]; nn[1] = nm[1] ? '#' : oc[0]; nn[2] = nm[1] ? oc[0] : 0; nn[3] = 0;
            if (tuned) { glyph(s, '[', 37, by + 1, 3, 1); glyph(s, '0', 57, by + 1, 3, 1); glyph(s, ']', 76, by + 1, 3, 1); }
            else ctext(s, cs, 64, by + 1, 3, 1);
            ru_text(&cv, RU_FB, 3, by + 8, nn, RU_LIT);
            ru_text(&cv, RU_F5, 106, by + 9, "CENT", RU_LIT);
        } else if ((look == 0 || look == 4) && v->have_pitch) {
            const int k = look == 4 ? 4 : 3, lw = 5 * k, lx = look == 4 ? 54 : 57;
            const int ac = shown < 0 ? -shown : shown;
            int n = far ? 3 : ac > 30 ? 3 : ac > 12 ? 2 : 1, i;
            if (look == 4) n = 1;
            glyph(s, (unsigned char)nm[0], lx, by, k, 1);
            if (nm[1]) ru_text(&cv, RU_F5, lx + lw + 3, by, "#", RU_LIT);
            ru_text(&cv, RU_F5, lx + lw + 3, by + 7 * k - 7, oc, RU_LIT);
            if (tuned) {
                glyph(s, '[', lx - 6 * k, by, k, 1);
                glyph(s, ']', lx + lw + 9, by, k, 1);
            } else for (i = 0; i < n; i++) {
                if (flat) glyph(s, '>', lx - 28 - i * 12, by + (7 * k - 14) / 2, 2, 1);
                else      glyph(s, '<', lx + lw + 16 + i * 12, by + (7 * k - 14) / 2, 2, 1);
            }
            if (look == 0 && !tuned && v->mode_auto) ru_text_c(&cv, RU_F5, 64, 44, cs, RU_LIT);
        } else if (look == 1 || look == 2 || !v->have_pitch) {
            if (look == 2) {
                int x, y;
                if (v->have_pitch && !tuned) {
                    double sp = (double)(shown < 0 ? -shown : shown) * 1.2;
                    if (far || sp > 48.0) sp = 48.0;
                    if (sp < 3.0) sp = 3.0;
                    s->phase += (flat ? 1.0 : -1.0) * sp * dt;
                    while (s->phase >= 12.0) s->phase -= 12.0;
                    while (s->phase < 0.0) s->phase += 12.0;
                }
                frame(s, 4, PG_STROBE - 5, 120, 11, 1);
                if (v->have_pitch)
                    for (y = PG_STROBE - 3; y <= PG_STROBE + 3; y++)
                        for (x = 6; x < 122; x++) {
                            const int q = tuned ? (x - 6) : (x + (y - PG_STROBE) + (int)s->phase);
                            if ((((q % 12) + 12) % 12) < 6) px(s, x, y, 1);
                        }
            } else if (look == 1) {
                pg_scale(s);
                if (tuned) fill(s, 56, 42, 17, 10, 1);
                else { fill(s, 56, 42, 17, 10, 0); frame(s, 56, 42, 17, 10, 1); }
                fill(s, xpos(s->nx) - 1, 41, 3, 11, 1);
                if (!v->have_pitch) fill(s, xpos(s->nx), 42, 1, 9, 0);
            }
            if (v->have_pitch) {
                glyph(s, (unsigned char)nm[0], 57, ny, 3, 1);
                if (nm[1]) ru_text(&cv, RU_F5, 75, ny, "#", RU_LIT);
                ru_text(&cv, RU_F5, 75, ny + 13, oc, RU_LIT);
                if (tuned) {
                    glyph(s, '[', 41, ny, 3, 1);
                    glyph(s, ']', 84, ny, 3, 1);
                } else if (flat) ru_text(&cv, RU_FB, 3, ny + 5, cs, RU_LIT);
                else ru_text(&cv, RU_FB, 125 - ru_width(RU_FB, cs), ny + 5, cs, RU_LIT);
            } else ru_text(&cv, RU_FB, 50, look == 1 || look == 2 ? ny + 5 : look == 3 ? by + 6 : by + 8, "- - -", RU_LIT);
        }
    } else {
        s->nx = TSC_REST; s->nv = 0.0; s->tin = 0.0;
        pg_poly(s, &cv, v, dt);
    }

    hold[0] = 0;
    if (v->hint > 0) hint_words(hold, v, (int)sizeof hold);
    else cat(hold, v->mode_auto ? "HOLD:MODE" : "HOLD:NEXT", (int)sizeof hold);
    sk_bottom(&cv, v->source == 0 ? "IN 1" : v->source == 1 ? "IN 2" : "IN 1+2", hold, 0, v->hint > 0);

    if (v->flash && v->hint <= 0) {        /* the foot first: its cell says what is coming */
        flash_words(msg, v->flash, (int)sizeof msg);
        sk_badge(&cv, msg);
    }
    if (v->muted) pg_walls(&cv);
    pg_tag(s, &cv, dt);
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
        if (!v->mode_auto) { char t2[2]; t2[0] = kString[v->target % 6]; t2[1] = 0; cat(tag, "C:", (int)sizeof tag); cat(tag, t2, (int)sizeof tag); }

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
                /* MUTE goes under the tag when the measure leaves it the room; on the Dwarf's own strip
                   (37 rows) it does not, and MUTE takes the tag's place */
                const int room = ny + 17 < Hu - 2 * (big ? 7 : 5);
                if (v->muted) badge(s, "MUTE", right ? W - 16 : 15, room ? ny + 9 : ny + 1);
            } else {
                /* the big looks keep the top for the note: tags go to the bottom corners */
                text(s, tag, 3, Hu - 8, 1, 1);
                if (v->muted) badge(s, "MUTE", W - 16, Hu - 8);
            }
        }
    }

    /* a knob or the foot just changed something: say it across the strip.
       Right after the widget appears, the build names itself instead. */
    if (v->flash) {
        char msg[24];
        const int by = (H - 5) / 2 - 7;
        flash_words(msg, v->flash, (int)sizeof msg);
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
    /* a picture goes whole or waits (BUILD16): everything that changed is priced first; if it cannot be
       paid nothing goes - unless it is more than the bucket will ever hold, then it goes band by band */
    if (!mandatory) {
        double total = 0.0;
        for (i = 0; i < nb; i++) {
            int y0 = i * 8, y1 = y0 + 8, y, c, c0 = TSC_STRIDE, c1 = -1;
            int bwid = ((int)s->w + 7) / 8;
            if (y1 > (int)s->h) y1 = (int)s->h;
            if (bwid > TSC_STRIDE) bwid = TSC_STRIDE;
            for (y = y0; y < y1; y++)
                for (c = 0; c < bwid; c++)
                    if (s->cur[y * TSC_STRIDE + c] != s->dev[y * TSC_STRIDE + c]) {
                        if (c < c0) c0 = c;
                        if (c > c1) c1 = c;
                    }
            if (c1 >= 0) total += (double)((c1 - c0 + 1) * (y1 - y0));
        }
        if (s->tokens < total && total <= TSC_BUCKET) { s->skipped++; return; }
    }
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
        __atomic_store_n(&s->tag.fresh, 1, __ATOMIC_RELEASE);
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

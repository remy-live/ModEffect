/* MFX -- the drawn screen (BUILD48).

   One fullscreen widget "screen" (ahw:fullscreen, Mono1, 128 x 64), drawn by
   the plugin from its own state, the way TRIO ECRAN does it on Remy's Dwarf.
   It is the screen of mfx-ecran-dwarf.html, "plein ecran" mode, in C:

     effect   the pedal itself in the middle, its three knobs where the
              encoders are, its LED, its name, its little animated drawing;
              the previous and next effects of the cycle peek in on both sides
     amp      the amp, drawn as what it is (blackface combo, tweed, Marshall
              head on a 4x12, Vox with its handle, Recto with its metal
              corners...), sliding to the next one when you change it
     tuner    the note, big, a needle on a gauge, FLAT / IN TUNE / SHARP
     pair     the two pedals under the two switches
     footer   what NAV and VALIDATE do, the lit one inverted

   Banners on top, for a moment: a popup (drawn: the firmware's would land on
   a screen that is not its own), a page-2 encoder that just moved, a switch
   being held.

   Everything comes from the same state, and the same strings, as the text of
   the firmware (render_displays): the two screens cannot contradict each
   other. Included from mfx.c after slot_step(). No libm, no allocation,
   bounded loops.

   Sending: TRIO's. The wanted picture is compared with the one the device
   already has; only the changed 8-line bands go, narrowed to byte columns,
   paid with tokens; the first frame of a showing goes whole. */

#ifndef MFX_SCREEN_H
#define MFX_SCREEN_H

#include "mfx-screen-types.h"
#include "ms_font.inc"

/* ------------------------------------------------------------ maths ----- */

static inline int ms_round(float x) { return (int)(x >= 0.0f ? x + 0.5f : x - 0.5f); }
static inline float ms_sin(float turns)
{
    turns -= (float)(int)turns;
    if (turns < 0.0f) turns += 1.0f;
    if (turns >= 1.0f) turns = 0.0f;
    return f_sin_turn(turns);
}
static inline float ms_cos(float turns) { return ms_sin(turns + 0.25f); }
static inline float ms_absf(float x) { return x < 0.0f ? -x : x; }

/* ------------------------------------------------------------ pixels ---- */

static void ms_px(MfxScreen* s, int x, int y, int ink)
{
    uint8_t* b;
    uint8_t m;
    x += s->ox; y += s->oy;
    if (x < s->cx0 || y < s->cy0 || x >= s->cx1 || y >= s->cy1) return;
    b = &s->fb[y * MS_STRIDE + (x >> 3)];
    m = (uint8_t)(0x80u >> (x & 7));
    if (ink) *b |= m; else *b &= (uint8_t)~m;
}
static void ms_fill(MfxScreen* s, int x, int y, int w, int h, int ink)
{
    if (w <= 0 || h <= 0 || w > 2 * MS_W || h > 2 * MS_H) return;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) ms_px(s, x + i, y + j, ink);
}
static void ms_hl(MfxScreen* s, int x, int y, int w, int ink)
{ for (int i = 0; i < w && i < 2 * MS_W; i++) ms_px(s, x + i, y, ink); }
static void ms_vl(MfxScreen* s, int x, int y, int h, int ink)
{ for (int j = 0; j < h && j < 2 * MS_H; j++) ms_px(s, x, y + j, ink); }
static void ms_rect(MfxScreen* s, int x, int y, int w, int h, int ink)
{
    if (w <= 0 || h <= 0) return;
    ms_hl(s, x, y, w, ink); ms_hl(s, x, y + h - 1, w, ink);
    ms_vl(s, x, y, h, ink); ms_vl(s, x + w - 1, y, h, ink);
}
static void ms_rrect(MfxScreen* s, int x, int y, int w, int h, int ink, int r)
{
    ms_hl(s, x + r, y, w - 2 * r, ink); ms_hl(s, x + r, y + h - 1, w - 2 * r, ink);
    ms_vl(s, x, y + r, h - 2 * r, ink); ms_vl(s, x + w - 1, y + r, h - 2 * r, ink);
    for (int k = 1; k < r; k++) {
        ms_px(s, x + r - k, y + k, ink);         ms_px(s, x + w - 1 - r + k, y + k, ink);
        ms_px(s, x + r - k, y + h - 1 - k, ink); ms_px(s, x + w - 1 - r + k, y + h - 1 - k, ink);
    }
}
static void ms_invert(MfxScreen* s, int x, int y, int w, int h)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int X = x + i + s->ox, Y = y + j + s->oy;
        if (X >= s->cx0 && X < s->cx1 && Y >= s->cy0 && Y < s->cy1)
            s->fb[Y * MS_STRIDE + (X >> 3)] ^= (uint8_t)(0x80u >> (X & 7));
    }
}
static void ms_line(MfxScreen* s, float fx0, float fy0, float fx1, float fy1, int ink)
{
    int x0 = ms_round(fx0), y0 = ms_round(fy0), x1 = ms_round(fx1), y1 = ms_round(fy1);
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (int n = 0; n < 512; n++) {
        int e2;
        ms_px(s, x0, y0, ink);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static void ms_circle(MfxScreen* s, int cx, int cy, int r, int ink)
{
    int x = r, y = 0, e = 1 - r;
    if (r < 1) { ms_px(s, cx, cy, ink); return; }
    while (x >= y) {
        ms_px(s, cx + x, cy + y, ink); ms_px(s, cx + y, cy + x, ink);
        ms_px(s, cx - y, cy + x, ink); ms_px(s, cx - x, cy + y, ink);
        ms_px(s, cx - x, cy - y, ink); ms_px(s, cx - y, cy - x, ink);
        ms_px(s, cx + y, cy - x, ink); ms_px(s, cx + x, cy - y, ink);
        y++;
        if (e < 0) e += 2 * y + 1;
        else { x--; e += 2 * (y - x) + 1; }
    }
}
static void ms_disc(MfxScreen* s, int cx, int cy, int r, int ink)
{
    float lim = (float)(r * r) + (float)r * 0.6f;
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++)
        if ((float)(x * x + y * y) <= lim) ms_px(s, cx + x, cy + y, ink);
}

/* ------------------------------------------------------------ text ------ */

static int ms_len(const char* t) { int n = 0; while (t && t[n] && n < 40) n++; return n; }
static int ms_tw(const char* t, int k) { int n = ms_len(t); return n ? (n * 4 - 1) * k : 0; }
static int ms_text(MfxScreen* s, int x, int y, const char* t, int k, int ink)
{
    if (!t) return x;
    for (int n = 0; t[n] && n < 40; n++) {
        int c = (unsigned char)t[n];
        const unsigned char* g;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c < 32 || c > 95) c = 32;
        g = MS_FONT[c - 32];
        for (int r = 0; r < 5; r++)
            for (int q = 0; q < 3; q++)
                if (g[r] & (4u >> q)) ms_fill(s, x + q * k, y + r * k, k, k, ink);
        x += 4 * k;
    }
    return x;
}
static void ms_ctext(MfxScreen* s, int cx, int y, const char* t, int k, int ink)
{ ms_text(s, cx - ms_tw(t, k) / 2, y, t, k, ink); }
/* at most n characters, centred */
static void ms_ctextn(MfxScreen* s, int cx, int y, const char* t, int n, int k, int ink)
{
    char b[24];
    int i = 0;
    if (n > 23) n = 23;
    for (; t && t[i] && i < n; i++) b[i] = t[i];
    b[i] = 0;
    ms_ctext(s, cx, y, b, k, ink);
}
static void ms_cat(char* d, const char* a, int cap)
{
    int n = ms_len(d);
    for (int i = 0; a && a[i] && n < cap - 1; i++) d[n++] = a[i];
    d[n] = 0;
}
/* the largest scale <= kmax at which t fits in w pixels */
static int ms_fit(const char* t, int w, int kmax)
{
    for (int k = kmax; k > 1; k--) if (ms_tw(t, k) <= w) return k;
    return 1;
}
static void ms_badge(MfxScreen* s, const char* t, int cx, int y, int inv)
{
    int w = ms_tw(t, 1) + 4;
    ms_fill(s, cx - (w >> 1), y, w, 7, inv ? 1 : 0);
    ms_rect(s, cx - (w >> 1), y, w, 7, 1);
    ms_ctext(s, cx, y + 1, t, 1, inv ? 0 : 1);
}

/* ------------------------------------------------------------ knobs ----- */

enum { LOOK_SKIRT = 0, LOOK_CHROME, LOOK_DARK };
/* 'skirt' lit on a dark panel, 'chrome' lit with a dark pointer, 'dark' a
   black knob on a lit panel. ink = colour of the panel's lettering. */
static void ms_knob(MfxScreen* s, int cx, int cy, int r, float v, int look, int ink)
{
    float a, sn, c;
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    a = (-135.0f + 270.0f * v) / 360.0f;
    sn = ms_sin(a); c = -ms_cos(a);
    ms_px(s, cx + ms_round(ms_sin(-0.375f) * (float)(r + 2)), cy - ms_round(ms_cos(-0.375f) * (float)(r + 2)), ink);
    ms_px(s, cx + ms_round(ms_sin(0.375f) * (float)(r + 2)), cy - ms_round(ms_cos(0.375f) * (float)(r + 2)), ink);
    ms_px(s, cx, cy - r - 2, ink);
    if (look == LOOK_DARK) {
        ms_disc(s, cx, cy, r, 0);
        ms_line(s, (float)cx + sn, (float)cy + c, (float)cx + sn * (float)r, (float)cy + c * (float)r, 1);
    } else if (look == LOOK_CHROME) {
        ms_disc(s, cx, cy, r, 1);
        ms_line(s, (float)cx, (float)cy, (float)cx + sn * (float)r, (float)cy + c * (float)r, 0);
    } else {
        ms_disc(s, cx, cy, r, 1);
        ms_disc(s, cx, cy, r - 2 < 1 ? 1 : r - 2, 0);
        ms_line(s, (float)cx, (float)cy, (float)cx + sn * (float)(r - 1), (float)cy + c * (float)(r - 1), 1);
    }
}

/* ------------------------------------------------------------ amps ------ */

enum { F_BF = 0, F_TW, F_MH, F_VX, F_JZ, F_RE, F_OR, F_HW, F_ST, F_JC, F_AC };
typedef struct { uint8_t fam, spk, w; } AmpLook;
/* the family that draws it, how many speakers, how wide (of 124) */
static const AmpLook MS_AMP_LOOK[AMP_N] = {
    [AMP_FENDER] = {F_BF, 2, 112}, [AMP_MARSHALL] = {F_MH, 4, 124}, [AMP_TWEED] = {F_TW, 1, 104},
    [AMP_AC30] = {F_VX, 2, 120},   [AMP_JAZZ] = {F_JZ, 1, 100},     [AMP_RECTO] = {F_RE, 4, 124},
    [AMP_DELUXE] = {F_BF, 1, 100}, [AMP_BASSMAN] = {F_TW, 4, 116},  [AMP_HIWATT] = {F_HW, 4, 124},
    [AMP_ORANGE] = {F_OR, 4, 120}, [AMP_STUDIO] = {F_ST, 1, 104},   [AMP_JC] = {F_JC, 2, 124},
    [AMP_CHAUD] = {F_ST, 1, 108},  [AMP_PIEZO] = {F_AC, 0, 112},    [AMP_ANTILARS] = {F_AC, 0, 112},
    [AMP_CORPS] = {F_AC, 0, 112},  [AMP_SUPER] = {F_BF, 4, 116},    [AMP_TWIN] = {F_BF, 2, 124},
    [AMP_FENDER_S] = {F_BF, 2, 112}, [AMP_MARSHALL_S] = {F_MH, 4, 124}, [AMP_TWEED_S] = {F_TW, 1, 104},
    [AMP_AC30_S] = {F_VX, 2, 120},   [AMP_JAZZ_S] = {F_JZ, 1, 100},     [AMP_RECTO_S] = {F_RE, 4, 124},
    [AMP_DELUXE_S] = {F_BF, 1, 100}, [AMP_BASSMAN_S] = {F_TW, 4, 116},  [AMP_HIWATT_S] = {F_HW, 4, 124},
    [AMP_ORANGE_S] = {F_OR, 4, 120}, [AMP_STUDIO_S] = {F_ST, 1, 104},   [AMP_JC_S] = {F_JC, 2, 124},
    [AMP_CHAUD_S] = {F_ST, 1, 108},  [AMP_SUPER_S] = {F_BF, 4, 116},    [AMP_TWIN_S] = {F_BF, 2, 124},
};

enum { TX_SILVER = 0, TX_TWEED, TX_OXBLOOD, TX_BASKET, TX_DIAMOND, TX_SLATS, TX_PLATE,
       TX_DOTS, TX_SPARSE, TX_COPPER, TX_WEAVE, TX_GRAIN };
static int ms_tex(int id, int i, int j)
{
    switch (id) {
    case TX_SILVER:  return (i + j) % 2 == 0 && j % 2 == 0;
    case TX_TWEED:   return (i + j) % 3 == 0;
    case TX_OXBLOOD: return i % 3 == 0 && j % 2 == 0;
    case TX_BASKET:  return ((i >> 1) + (j >> 1)) % 2 == 0 && (i + j) % 2 == 0;
    case TX_DIAMOND: return (i + j) % 6 == 0 || (i - j + 600) % 6 == 0;
    case TX_SLATS:   return i % 3 == 0;
    case TX_PLATE:   return (i + 2 * j) % 6 == 0 || (i - 2 * j + 600) % 6 == 3;
    case TX_DOTS:    return i % 2 == 0 && j % 2 == 0;
    case TX_SPARSE:  return i % 4 == 0 && j % 3 == 0;
    case TX_COPPER:  return (i + 2 * j) % 4 == 0;
    case TX_WEAVE:   return (((i >> 1) & 1) ^ ((j >> 1) & 1)) == 1;
    case TX_GRAIN: {
        int w = ms_round(ms_sin(((float)i / 7.0f + (float)j) * 0.15915494f) * 1.2f);
        return ((j + w) % 3 + 3) % 3 == 0;
    }
    }
    return 0;
}
static void ms_pat(MfxScreen* s, int x, int y, int w, int h, int id)
{
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h && j < MS_H; j++) for (int i = 0; i < w && i < 2 * MS_W; i++)
        ms_px(s, x + i, y + j, ms_tex(id, i, j));
}
static void ms_speakers(MfxScreen* s, int n, int x, int y, int w, int h)
{
    int cols, rows, r, a, b;
    if (n <= 0) return;
    cols = n == 4 ? 2 : n; rows = n == 4 ? 2 : 1;
    a = w / cols / 2 - 2; b = h / rows / 2 - 1;
    r = a < b ? a : b;
    if (r < 2) r = 2;
    for (int j = 0; j < rows; j++) for (int i = 0; i < cols; i++) {
        int cx = x + ms_round(((float)i + 0.5f) * (float)w / (float)cols);
        int cy = y + ms_round(((float)j + 0.5f) * (float)h / (float)rows);
        ms_disc(s, cx, cy, r + 1, 0);
        ms_circle(s, cx, cy, r, 1);
        if (r >= 4) ms_circle(s, cx, cy, ms_round((float)r * 0.4f), 1);
        ms_px(s, cx, cy, 1);
    }
}
static void ms_corner(MfxScreen* s, int x, int y) { ms_fill(s, x, y, 3, 3, 1); }

typedef struct { int kx[3], ky, kr, ly, vy, ph; } AmpLayout;
typedef struct { float v[3]; char lab[3][9]; char val[3][9]; } Knobs3;

static void ms_amp_knobs(MfxScreen* s, const AmpLayout* L, const Knobs3* k, int lit, int look, int yoff)
{
    int ink = lit ? 0 : 1;
    for (int i = 0; i < 3; i++) {
        ms_knob(s, L->kx[i], L->ky + yoff, L->kr, k->v[i], look, ink);
        ms_ctextn(s, L->kx[i], L->ly + yoff, k->lab[i], 8, 1, ink);
        ms_ctextn(s, L->kx[i], L->vy + yoff, k->val[i], 8, 1, ink);
    }
}

/* one amp inside (X, Y, Wb, Hb), as the mock-up draws it */
static void ms_draw_amp(MfxScreen* s, int amp, int X, int Y, int Wb, int Hb, const AmpLayout* L, const Knobs3* kn)
{
    const AmpLook lk = MS_AMP_LOOK[amp < 0 || amp >= AMP_N ? 0 : amp];
    const int w = ms_round((float)lk.w * (float)Wb / 124.0f), x = X + (Wb - w) / 2;
    const int y = Y, h = Hb, P = L->ph, gy = y + P + 1, gh = h - P - 1;
    if (lk.fam == F_VX || lk.fam == F_JZ) {          /* a handle, standing above the box */
        int hw = ms_round((float)w * 0.22f), hx = x + (w - hw) / 2;
        ms_hl(s, hx + 1, y - 3, hw - 2, 1); ms_vl(s, hx, y - 2, 2, 1); ms_vl(s, hx + hw - 1, y - 2, 2, 1);
    }
    switch (lk.fam) {
    case F_BF:                                       /* blackface: silver strip, sparkly grille */
        ms_rrect(s, x, y, w, h, 1, 2); ms_hl(s, x + 2, y + P - 1, w - 4, 1);
        ms_pat(s, x + 3, gy + 1, w - 6, gh - 3, TX_SILVER); ms_rect(s, x + 2, gy, w - 4, gh - 1, 1);
        ms_speakers(s, lk.spk, x + 4, gy + 1, w - 8, gh - 3);
        ms_line(s, (float)(x + 6), (float)(gy + gh - 5), (float)(x + 12), (float)(gy + gh - 7), 1);
        ms_px(s, x + 13, gy + gh - 8, 1);
        ms_amp_knobs(s, L, kn, 0, LOOK_SKIRT, 0);
        break;
    case F_TW:                                       /* tweed: rounded, chrome strip, oxblood grille */
        ms_rrect(s, x, y, w, h, 1, 3); ms_pat(s, x + 1, y + 1, w - 2, h - 2, TX_TWEED);
        ms_fill(s, x + 3, y + 2, w - 6, P - 2, 1); ms_rect(s, x + 3, y + 2, w - 6, P - 2, 0);
        ms_fill(s, x + 4, gy + 1, w - 8, gh - 3, 0); ms_pat(s, x + 5, gy + 2, w - 10, gh - 5, TX_OXBLOOD);
        ms_rect(s, x + 4, gy + 1, w - 8, gh - 3, 1);
        ms_speakers(s, lk.spk, x + 6, gy + 2, w - 12, gh - 5);
        ms_amp_knobs(s, L, kn, 1, LOOK_DARK, 0);
        break;
    case F_MH: {                                     /* head on a 4x12: gold panel, checker */
        int hh = P, hw = w - 8, hx = x + 4;
        ms_rrect(s, hx, y, hw, hh, 1, 2); ms_fill(s, hx + 2, y + 2, hw - 4, hh - 4, 1);
        ms_rrect(s, x, y + hh + 1, w, h - hh - 1, 1, 2);
        ms_pat(s, x + 3, y + hh + 3, w - 6, h - hh - 5, TX_BASKET); ms_rect(s, x + 2, y + hh + 2, w - 4, h - hh - 3, 1);
        ms_speakers(s, lk.spk, x + 4, y + hh + 3, w - 8, h - hh - 5);
        ms_badge(s, "M", x + (w >> 1), y + hh + 2, 1);
        ms_amp_knobs(s, L, kn, 1, LOOK_DARK, 0);
        break;
    }
    case F_VX:                                       /* Vox: copper panel, diamonds, the badge */
        ms_rrect(s, x, y, w, h, 1, 2);
        ms_pat(s, x + 2, y + 1, w - 4, P - 2, TX_COPPER);
        for (int k = 0; k < 3; k++) ms_fill(s, L->kx[k] - 12, L->ly - 1, 24, 12, 0);
        ms_hl(s, x + 1, y + P - 1, w - 2, 1);
        ms_pat(s, x + 2, gy, w - 4, gh - 2, TX_DIAMOND);
        ms_line(s, (float)(x + 1), (float)gy, (float)(x + 6), (float)(gy + 5), 1);
        ms_line(s, (float)(x + w - 2), (float)gy, (float)(x + w - 7), (float)(gy + 5), 1);
        ms_speakers(s, lk.spk, x + 4, gy + 1, w - 8, gh - 3);
        ms_badge(s, "VOX", x + (w >> 1), gy + ((gh >> 1) - 4 > 0 ? (gh >> 1) - 4 : 0), 1);
        ms_amp_knobs(s, L, kn, 0, LOOK_DARK, 0);
        break;
    case F_JZ:                                       /* small jazz combo: slats */
        ms_rrect(s, x, y, w, h, 1, 2); ms_hl(s, x + 2, y + P - 1, w - 4, 1);
        ms_pat(s, x + 3, gy, w - 6, gh - 2, TX_SLATS); ms_speakers(s, lk.spk, x + 4, gy, w - 8, gh - 2);
        ms_amp_knobs(s, L, kn, 0, LOOK_CHROME, 0);
        break;
    case F_JC:                                       /* Roland JC: wide, flat, silver frame */
        ms_rect(s, x, y, w, h, 1); ms_rect(s, x + 1, y + 1, w - 2, h - 2, 0); ms_rect(s, x + 2, y + 2, w - 4, h - 4, 1);
        ms_hl(s, x + 3, y + P - 1, w - 6, 1);
        ms_pat(s, x + 4, gy + 1, w - 8, gh - 4, TX_SLATS); ms_speakers(s, lk.spk, x + 6, gy + 1, w - 12, gh - 4);
        ms_amp_knobs(s, L, kn, 0, LOOK_CHROME, 0);
        break;
    case F_RE: {                                     /* Recto: diamond plate, metal corners */
        int hh = P;
        ms_rect(s, x + 2, y, w - 4, hh, 1); ms_hl(s, x + 3, y + 1, w - 6, 1); ms_pat(s, x + 3, y + 1, w - 6, 2, TX_PLATE);
        ms_corner(s, x + 2, y); ms_corner(s, x + w - 5, y); ms_corner(s, x + 2, y + hh - 3); ms_corner(s, x + w - 5, y + hh - 3);
        ms_rect(s, x, y + hh + 1, w, h - hh - 1, 1); ms_pat(s, x + 2, y + hh + 3, w - 4, h - hh - 5, TX_SPARSE);
        ms_speakers(s, lk.spk, x + 4, y + hh + 3, w - 8, h - hh - 5);
        ms_corner(s, x, y + hh + 1); ms_corner(s, x + w - 3, y + hh + 1); ms_corner(s, x, y + h - 3); ms_corner(s, x + w - 3, y + h - 3);
        ms_amp_knobs(s, L, kn, 0, LOOK_CHROME, 1);
        break;
    }
    case F_OR: {                                     /* Orange: picture frame, lit panel, weave */
        int hh = P;
        ms_rect(s, x + 2, y, w - 4, hh, 1); ms_rect(s, x + 4, y + 2, w - 8, hh - 4, 1); ms_fill(s, x + 5, y + 3, w - 10, hh - 6, 1);
        ms_rect(s, x, y + hh + 1, w, h - hh - 1, 1); ms_rect(s, x + 2, y + hh + 3, w - 4, h - hh - 5, 1);
        ms_pat(s, x + 3, y + hh + 4, w - 6, h - hh - 7, TX_WEAVE); ms_speakers(s, lk.spk, x + 4, y + hh + 4, w - 8, h - hh - 7);
        ms_disc(s, x + 9, y + hh - 6, 2, 0);
        ms_amp_knobs(s, L, kn, 1, LOOK_DARK, 0);
        break;
    }
    case F_HW: {                                     /* Hiwatt: plain head, white border */
        int hh = P, hx = x + 6, hw = w - 12;
        ms_rect(s, hx, y, hw, hh, 1); ms_rect(s, hx + 2, y + 2, hw - 4, hh - 4, 1);
        ms_rect(s, x, y + hh + 1, w, h - hh - 1, 1); ms_pat(s, x + 2, y + hh + 3, w - 4, h - hh - 5, TX_SPARSE);
        ms_speakers(s, lk.spk, x + 4, y + hh + 3, w - 8, h - hh - 5);
        ms_amp_knobs(s, L, kn, 0, LOOK_SKIRT, 0);
        break;
    }
    case F_ST:                                       /* modern combo: fine dots */
        ms_rrect(s, x, y, w, h, 1, 2); ms_pat(s, x + 1, y + 1, w - 2, 1, TX_DOTS); ms_pat(s, x + 1, y + h - 2, w - 2, 1, TX_DOTS);
        ms_hl(s, x + 2, y + P - 1, w - 4, 1);
        ms_pat(s, x + 3, gy, w - 6, gh - 2, TX_DOTS); ms_speakers(s, lk.spk, x + 4, gy, w - 8, gh - 2);
        ms_amp_knobs(s, L, kn, 0, LOOK_CHROME, 0);
        break;
    default: {                                       /* acoustic preamp: cream plate, wood, sound hole */
        int cx = x + (w >> 1), cy, r;
        ms_rrect(s, x, y, w, h, 1, 2); ms_fill(s, x + 2, y + 2, w - 4, P - 3, 1);
        ms_pat(s, x + 2, gy, w - 4, gh - 2, TX_GRAIN);
        cy = gy + (gh >> 1) - 1;
        r = (gh >> 1) - 1; if (r > 7) r = 7; if (r < 2) r = 2;
        ms_disc(s, cx, cy, r + 2, 0); ms_circle(s, cx, cy, r + 1, 1); ms_disc(s, cx, cy, r - 1, 0);
        if (r > 3) ms_circle(s, cx, cy, r - 1, 1);
        ms_amp_knobs(s, L, kn, 1, LOOK_DARK, 0);
        break;
    }
    }
}

/* ------------------------------------------------------------ effects --- */

enum { IC_DRIVE = 0, IC_FUZZ, IC_CHORUS, IC_DELAY, IC_SOLO, IC_COMP, IC_TREM, IC_OCT, IC_REV, IC_AMP, IC_TUNER };
static int ms_icon_of(int slot)
{
    switch (slot) {
    case FX_DRIVE: return IC_DRIVE;
    case FX_FUZZ: return IC_FUZZ;
    case FX_CHORUS: return IC_CHORUS;
    case FX_DELAY: return IC_DELAY;
#ifdef MFX_ACOUSTIC
    case FX_SOLO: return IC_COMP;
#else
    case FX_SOLO: return IC_SOLO;
#endif
    case FX_TREM: return IC_TREM;
    case FX_OCTAVE: return IC_OCT;
    case SLOT_REVERB: return IC_REV;
    case SLOT_AMP: return IC_AMP;
    default: return IC_TUNER;
    }
}
static float ms_wave(int kind, int which, float t, float ph)
{
    switch (kind) {
    case IC_DRIVE:  return f_tanh_poly(2.5f * ms_sin(2.0f * t + ph)) / 0.98661429f;
    case IC_FUZZ:   return ms_sin(2.0f * t + ph) >= 0.0f ? 1.0f : -1.0f;
    case IC_CHORUS: return which ? 0.85f * ms_sin(2.0f * t - ph + 0.2069f) : 0.85f * ms_sin(2.0f * t + ph);
    case IC_TREM:   return ms_sin(7.0f * t) * (0.2f + 0.8f * ms_absf(ms_sin(0.5f * (t + ph))));
    case IC_OCT:    return which ? 0.9f * ms_sin(t + ph * 0.5f) : 0.9f * ms_sin(2.0f * t + ph);
    case IC_COMP: { float v = ms_sin(3.0f * t + ph); return v > 0.45f ? 0.45f : (v < -0.45f ? -0.45f : v); }
    }
    return 0.0f;
}
static void ms_curve(MfxScreen* s, int x, int y, int w, int h, int kind, int which, float ph)
{
    int lx = 0, ly = 0;
    for (int i = 0; i < w; i++) {
        float t = w > 1 ? (float)i / (float)(w - 1) : 0.0f, v = ms_wave(kind, which, t, ph);
        int yy;
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        yy = y + ms_round((1.0f - v) * 0.5f * (float)(h - 1));
        if (i) ms_line(s, (float)lx, (float)ly, (float)(x + i), (float)yy, 1);
        lx = x + i; ly = yy;
    }
}
static void ms_icon(MfxScreen* s, int kind, int x, int y, int w, int h, float ph)
{
    switch (kind) {
    case IC_DRIVE: case IC_FUZZ: case IC_TREM: case IC_COMP:
        ms_curve(s, x, y, w, h, kind, 0, ph);
        if (kind == IC_COMP) { ms_hl(s, x, y, w, 1); ms_hl(s, x, y + h - 1, w, 1); }
        break;
    case IC_CHORUS: case IC_OCT:
        ms_curve(s, x, y, w, h, kind, 0, ph); ms_curve(s, x, y, w, h, kind, 1, ph);
        break;
    case IC_DELAY: {
        float step = (float)w / 5.0f, sh = ph * step, g = 1.0f;
        for (int k = 0; k < 5; k++) {
            int xx = ms_round((float)x + (float)k * step + sh), bh = ms_round((float)h * g);
            if (bh < 1) bh = 1;
            if (xx + 2 < x + w) ms_fill(s, xx, y + h - bh, 2, bh, 1);
            g *= 0.68f;
        }
        break;
    }
    case IC_REV:
        for (int k = 0; k < 4; k++) {
            float q = (float)k + ph * 4.0f;
            q -= (float)((int)(q / 4.0f)) * 4.0f;
            float r = q / 4.0f * (float)h * 1.6f + 1.0f;
            for (int a = 0; a <= 180; a += 4) {
                int xx = x + (w >> 1) + ms_round(ms_cos((float)a / 360.0f) * r * 1.6f);
                int yy = y + h - 1 - ms_round(ms_sin((float)a / 360.0f) * r * 0.55f);
                if (xx >= x && xx < x + w && yy >= y) ms_px(s, xx, yy, 1);
            }
        }
        break;
    case IC_SOLO: {
        int cx = x + (w >> 1), b = ms_round(ms_absf(ms_sin(ph)) * 2.0f);
        ms_line(s, (float)cx, (float)(y + b), (float)cx, (float)(y + h - 1), 1);
        ms_line(s, (float)cx, (float)(y + b), (float)(cx - 3), (float)(y + b + 3), 1);
        ms_line(s, (float)cx, (float)(y + b), (float)(cx + 3), (float)(y + b + 3), 1);
        break;
    }
    case IC_AMP: {                                   /* a little cab, one cone */
        int cw = h + 6, cx = x + (w - cw) / 2;
        ms_rect(s, cx, y, cw, h, 1);
        ms_circle(s, cx + cw / 2, y + h / 2, h / 2 - 1 > 1 ? h / 2 - 1 : 1, 1);
        break;
    }
    default: {                                       /* the tuner: an arc and a needle */
        int cx = x + (w >> 1), cy = y + h - 1, r = h - 1;
        for (int a = -60; a <= 60; a += 10)
            ms_px(s, cx + ms_round(ms_sin((float)a / 360.0f) * (float)r * 1.4f), cy - ms_round(ms_cos((float)a / 360.0f) * (float)r), 1);
        ms_line(s, (float)cx, (float)cy, (float)(cx + 2), (float)(cy - r + 1), 1);
        break;
    }
    }
}

/* ------------------------------------------------------------ state ----- */

static const char* ms_slot_short(const Mfx* m, int sl)
{
    return sl == SLOT_AMP ? amp_foot_name(m->amp_cur) : slot_name(sl);
}

/* the three knobs of page 1, as the encoders carry them */
static void ms_knobs_of(const Mfx* m, Knobs3* k)
{
    for (int e = 0; e < 3; e++) {
        const ParamSpec* sp = enc_spec(m, 0, e);
        const float v = m->pval[sp->port];
        k->v[e] = p_norm(sp, v);
        snprintf(k->lab[e], sizeof k->lab[e], "%s", sp->label);
        p_format(sp, v, k->val[e]);
        rtrim(k->val[e]);
    }
}

static float ms_phase(const MfxScreen* s, int period_steps)
{
    return (float)(s->tick % period_steps) / (float)period_steps;
}

static void ms_led(MfxScreen* s, int cx, int cy, int on)
{
    if (on) { ms_disc(s, cx, cy, 2, 1); if ((s->tick % 16) < 8) ms_circle(s, cx, cy, 4, 1); }
    else ms_circle(s, cx, cy, 2, 1);
}

/* ------------------------------------------------------------ bodies ---- */

static void ms_knobs_of_slot(const Mfx* m, int sl, Knobs3* k)
{
    for (int e = 0; e < 3; e++) {
        const ParamSpec* sp = (sl == SLOT_AMP) ? &AMP_PARAM[e] : (sl == SLOT_REVERB) ? &REV_PARAM[e]
                            : (sl < N_FX ? &FX_PARAM[sl][e] : enc_spec(m, 0, e));
        const float v = m->pval[sp->port];
        k->v[e] = p_norm(sp, v);
        snprintf(k->lab[e], sizeof k->lab[e], "%s", sp->label);
        p_format(sp, v, k->val[e]);
        rtrim(k->val[e]);
    }
}

static void ms_body_effect(MfxScreen* s, const Mfx* m, int sel)
{
    static const int KX[3] = { 42, 64, 86 };
    Knobs3 k;
    const int on = slot_on(m, sel);
    const char* nm = slot_name(sel);
    if (sel == m->sel) ms_knobs_of(m, &k); else ms_knobs_of_slot(m, sel, &k);

    /* the pedal itself */
    ms_rrect(s, 30, 0, 68, 56, 1, 3);
    ms_px(s, 33, 2, 1); ms_px(s, 94, 2, 1); ms_px(s, 33, 53, 1); ms_px(s, 94, 53, 1);
    if (m->tap_mode && sel == m->sel && has_tempo(sel)) {
        /* tapping: the tempo, big, and a beat that flashes at it */
        char t[12];
        const double ms_now = (double)m->now * 1000.0 / (double)(m->fs > 0 ? m->fs : 48000);
        const double per = m->dl_time_target_ms > 20.0f ? (double)m->dl_time_target_ms : 500.0;
        const int beat = (ms_now - per * (double)(long)(ms_now / per)) < per * 0.25;
        ms_ctext(s, 64, 3, m->tap_count ? "TAP AGAIN" : "TAP TEMPO", 1, 1);
        snprintf(t, sizeof t, "%d MS", (int)(m->dl_time_target_ms + 0.5f));
        ms_ctext(s, 64, 11, t, ms_fit(t, 50, 2), 1);
        if (beat && !m->tap_count) { ms_disc(s, 36, 15, 3, 1); ms_disc(s, 92, 15, 3, 1); }
        else { ms_circle(s, 36, 15, 3, 1); ms_circle(s, 92, 15, 3, 1); }
    } else
    for (int i = 0; i < 3; i++) {
        ms_knob(s, KX[i], 9, 5, k.v[i], LOOK_CHROME, 1);
        ms_ctextn(s, KX[i], 17, k.lab[i], 5, 1, 1);
        ms_ctextn(s, KX[i], 23, k.val[i], 5, 1, 1);
    }
    ms_led(s, 64, 33, on);
    ms_ctext(s, 64, 38, nm, ms_fit(nm, 62, 2), 1);
    /* it moves while it plays, it stands still when it is off */
    ms_icon(s, ms_icon_of(sel), 36, 49, 56, 5, on ? ms_phase(s, 24) : 0.0f);

    /* the neighbours of the cycle, peeking in */
    for (int d = -1; d <= 1; d += 2) {
        int n = slot_step(m, sel, d), x = d < 0 ? 0 : 101;
        if (n == sel) continue;
        ms_rrect(s, x, 8, 27, 40, 1, 2);
        ms_ctext(s, x + 13, 13, d < 0 ? "<" : ">", 1, 1);
        ms_ctextn(s, x + 13, 22, ms_slot_short(m, n), 6, 1, 1);
        ms_led(s, x + 13, 31, 0);
        if (slot_on(m, n) && n != SLOT_TUNER) ms_disc(s, x + 13, 31, 2, 1);
        ms_icon(s, ms_icon_of(n), x + 4, 37, 19, 7, 0.0f);
    }
}

static void ms_body_amp(MfxScreen* s, const Mfx* m)
{
    static const AmpLayout L = { { 24, 64, 104 }, 12, 5, 20, 26, 30 };
    Knobs3 k;
    const int ox0 = s->ox, cy1 = s->cy1;
    if (m->sel == SLOT_AMP) ms_knobs_of(m, &k); else ms_knobs_of_slot(m, SLOT_AMP, &k);
    if (s->cy1 > 51 + s->oy) s->cy1 = 51 + s->oy;
    if (s->slide_t > 0.0) {
        /* eased; the pace of the pictures is set by ms_tick (MS_MOVE_S) */
        float p = 1.0f - (float)(s->slide_t / MS_SLIDE_S), e;
        if (p < 0.0f) p = 0.0f;
        if (p > 1.0f) p = 1.0f;
        e = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);
        s->ox = ox0 + ms_round(-(float)s->slide_dir * e * (float)MS_W);
        ms_draw_amp(s, s->amp_prev, 0, 4, 128, 46, &L, &k);
        s->ox = ox0 + ms_round((float)s->slide_dir * (1.0f - e) * (float)MS_W);
        ms_draw_amp(s, m->amp_cur, 0, 4, 128, 46, &L, &k);
        s->ox = ox0;
    } else {
        ms_draw_amp(s, m->amp_cur, 0, 4, 128, 46, &L, &k);
    }
    s->cy1 = cy1;

    ms_ctext(s, 4, 51, "<", 1, 1);
    ms_ctext(s, 123, 51, ">", 1, 1);
    ms_ctext(s, 64, 51, amp_voice_name(m->amp_cur), 1, 1);
    if (m->amp_pick && (s->tick % 8) < 5) {          /* choosing: the name blinks, inverted */
        int w = ms_tw(amp_voice_name(m->amp_cur), 1) + 4;
        ms_invert(s, 64 - w / 2 - 1, 50, w + 1, 7);
    }
    if (!m->amp_on) ms_badge(s, "BYPASS", 64, 0, 1);
}

static const char* const MS_NOTE[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static void ms_body_tuner(MfxScreen* s, const Mfx* m)
{
    /* TUNER ECRAN's screen, as Remy validated it on his Dwarf: the strings
       or AUTO on top, the note big, a needle with mass on -50..+50, the box
       that fills when in tune, a thin frame when muted. Drawn into its own
       picture, then copied with our offsets (zoom, slide, page 2). */
    TunerView v;
    double dt = s->clock - s->tsc_clock;
    memset(&v, 0, sizeof v);
    if (m->tuner_on && m->tuner) tuner_view(m->tuner, &v);
    else { v.mode_auto = 1; v.flash = "SW 2 = START"; }
    if (dt < 0.0 || dt > 0.5) dt = 0.04;
    s->tsc_clock = s->clock;
    tsc_render(&s->tsc, &v, dt);
    for (int y = 0; y < MS_H; y++)
        for (int x = 0; x < MS_W; x++)
            ms_px(s, x, y, (s->tsc.cur[y * TSC_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1);
}

/* two pedals, one under each switch */
static void ms_body_pair(MfxScreen* s, const Mfx* m)
{
    const int who[2] = { m->pair_nav, m->pair_val };
    for (int i = 0; i < 2; i++) {
        int x = i ? 66 : 2, sl = who[i], on = slot_on(m, sl);
        const char* nm = ms_slot_short(m, sl);
        ms_rrect(s, x, 1, 60, 54, 1, 3);
        ms_ctext(s, x + 30, 4, nm, ms_fit(nm, 56, 2), 1);
        ms_fill(s, x + 18, 16, 25, 7, 1);                 /* which foot */
        ms_ctext(s, x + 30, 17, i ? "SW 2" : "SW 1", 1, 0);
        ms_led(s, x + 30, 29, on);
        ms_icon(s, ms_icon_of(sl), x + 6, 38, 48, 8, on ? ms_phase(s, 24) : 0.0f);
        if (m->pair_last == sl) ms_hl(s, x + 20, 50, 20, 1);   /* the encoders follow this one */
    }
}

/* ------------------------------------------------------------ banners --- */

static void ms_banner(MfxScreen* s, const char* title, const char* body, const char* sub, float bar)
{
    int k;
    ms_fill(s, 8, 11, 112, 37, 0);
    ms_rect(s, 9, 12, 110, 35, 1);
    ms_fill(s, 9, 12, 110, 9, 1);
    ms_ctextn(s, 64, 14, title, 26, 1, 0);
    k = ms_fit(body, 104, 2);
    ms_ctextn(s, 64, k == 2 ? 24 : 27, body, 26, k, 1);
    if (bar >= 0.0f) {
        int w = ms_round((bar > 1.0f ? 1.0f : bar) * 92.0f);
        ms_rect(s, 17, 38, 94, 5, 1);
        ms_fill(s, 18, 39, w, 3, 1);
    } else if (sub && sub[0]) {
        ms_ctextn(s, 64, 38, sub, 26, 1, 1);
    }
}

static void ms_overlays(MfxScreen* s, const Mfx* m)
{
    /* the looper holds the effects that follow it: say so in a corner */
    if (m->cut_active && s->zoom >= 0.999f && m->pair_state == PAIR_OFF) ms_badge(s, "CUT", 12, 0, 1);
    if (m->scene_cur > 0 && s->zoom >= 0.999f && m->pair_state == PAIR_OFF && s->pg < 0.001f && m->sel != SLOT_TUNER) {
        char b[4] = { 'S', (char)('0' + m->scene_cur), 0, 0 };
        ms_badge(s, b, 117, 0, 1);
    }
    if (m->hold_what != HOLD_NONE && m->hold_what < 8) {
        ms_banner(s, "HOLD", HOLD_WORD[m->hold_what], NULL, m->hold_prog);
        return;
    }
    if (s->msg_t > 0.0) {
        ms_banner(s, s->msg_title, s->msg_body, NULL, -1.0f);
        return;
    }
    if (s->p2_t > 0.0) {
        const Disp *d4 = &m->disp[D_ENC4], *d5 = &m->disp[D_ENC5], *d6 = &m->disp[D_ENC6];
        char t[28] = "", b[28] = "", u[28] = "";
        if (s->p2_which == 2) {
            ms_cat(t, d6->label, 28); ms_cat(t, " ", 28); ms_cat(t, d6->unit, 28);
            ms_cat(b, d6->value, 28);
            ms_banner(s, t, b, NULL, -1.0f);
        } else if (!strcmp(d4->label, "EFFECT")) {
            ms_cat(t, "EFFECT ", 28); ms_cat(t, d4->unit, 28);
            ms_cat(b, d4->value, 28);
            ms_cat(u, d5->label, 28); ms_cat(u, " ", 28); ms_cat(u, d5->value, 28);
            ms_banner(s, t, b, u, -1.0f);
        } else {
            ms_cat(t, d4->label, 28); ms_cat(t, " ", 28); ms_cat(t, d4->unit, 28);
            ms_cat(b, d5->value, 28);
            if (d5->unit[0]) { ms_cat(b, " ", 28); ms_cat(b, d5->unit, 28); }
            ms_banner(s, t, b, NULL, d5->indicator);
        }
    }
}

/* ------------------------------------------------------------ footer ---- */

static void ms_footer(MfxScreen* s, const Mfx* m)
{
    const Disp *dn = &m->disp[D_NAV], *dv = &m->disp[D_VALIDATE];
    char l[20] = "", r[20] = "";
    int normal = !m->tuner_on && m->pair_state == PAIR_OFF && !m->tap_mode && !m->amp_pick
                 && m->hold_what == HOLD_NONE;
    int linv = 0, rinv;

    if (m->tuner_on) ms_cat(l, "NAV EXIT", 20);
    else if (m->pair_state == PAIR_LIVE) {
        ms_cat(l, dn->label, 20); ms_cat(l, " ", 20); ms_cat(l, dn->value, 20);
        linv = dn->led_colour != LV2_HMI_LED_Colour_Off;
    } else if (m->tap_mode || m->amp_pick) ms_cat(l, "NAV OK", 20);
#ifdef MFX_SCREEN_ED
    else { ms_cat(l, "NEXT>", 20); ms_cat(l, ms_slot_short(m, slot_step(m, m->sel, 1)), 20); }
#else
    else { ms_cat(l, "NAV>", 20); ms_cat(l, ms_slot_short(m, slot_step(m, m->sel, 1)), 20); }
#endif

    if (m->tuner_on) ms_cat(r, (m->tuner && tuner_is_muted(m->tuner)) ? "MUTED" : "LIVE", 20);
    else if (normal) ms_cat(r, dv->value, 20);
    else { ms_cat(r, dv->label, 20); if (dv->value[0]) { ms_cat(r, " ", 20); ms_cat(r, dv->value, 20); } }
    rinv = dv->led_colour != LV2_HMI_LED_Colour_Off;
    if (m->tuner_on) rinv = m->tuner && tuner_is_muted(m->tuner);

    ms_hl(s, 0, 57, MS_W, 1);
    ms_ctextn(s, 31, 59, l, 15, 1, 1);
    ms_ctextn(s, 96, 59, r, 15, 1, 1);
    if (linv) ms_invert(s, 0, 58, 63, 6);
    if (rinv) ms_invert(s, 64, 58, 64, 6);
}

/* ------------------------------------------------------------ moving --- */

static int ms_nav_style(const Mfx* m)
{
    int v = (int)(*m->port[P_SCREEN_NAV] + 0.5f);
    return v < NAV_ZOOM || v > NAV_DIRECT ? NAV_ZOOM : v;
}
static float ms_ease(float p)
{
    if (p < 0.0f) p = 0.0f;
    if (p > 1.0f) p = 1.0f;
    return 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);
}

/* the body of one slot, the footer left out (it stays put while bodies move) */
static void ms_body_of(MfxScreen* s, const Mfx* m, int sl)
{
    if (sl == SLOT_TUNER) ms_body_tuner(s, m);
    else if (sl == SLOT_AMP) ms_body_amp(s, m);
    else ms_body_effect(s, m, sl);
}

/* the whole chain, zoomed out: every slot, on or off, the cable through them */
#define MB_W 30
#define MB_H 40
#define MB_Y 10
#define MB_PITCH 36
static void ms_dotted(MfxScreen* s, int x, int y, int w, int h)
{
    for (int i = 0; i < w; i += 2) { ms_px(s, x + i, y, 1); ms_px(s, x + i, y + h - 1, 1); }
    for (int j = 0; j < h; j += 2) { ms_px(s, x, y + j, 1); ms_px(s, x + w - 1, y + j, 1); }
}
static void ms_board(MfxScreen* s, const Mfx* m)
{
    char pos[12];
    ms_hl(s, 0, 30, MS_W, 1);                        /* the cable */
    for (int k = 0; k < N_SLOT; k++) {
        int x = ms_round(64.0f - MB_W / 2 + ((float)k - s->cam) * MB_PITCH), live = slot_live(m, k);
        int cx = x + MB_W / 2, on = slot_on(m, k);
        if (x > MS_W || x + MB_W < 0) continue;
        ms_fill(s, x, MB_Y, MB_W, MB_H, 0);
        if (live) ms_rrect(s, x, MB_Y, MB_W, MB_H, 1, 2);
        else { ms_dotted(s, x, MB_Y, MB_W, MB_H); for (int i = 1; i < MB_W - 1; i += 3) ms_px(s, x + i, 30, 1); }
        ms_ctextn(s, cx, MB_Y + 4, ms_slot_short(m, k), 6, 1, 1);
        if (!live) ms_ctext(s, cx, MB_Y + 16, "OUT", 1, 1);
        else if (k == SLOT_TUNER) ms_circle(s, cx, MB_Y + 18, 2, 1);
        else ms_led(s, cx, MB_Y + 18, on);
        if (live && !slot_visible(m, k)) ms_ctext(s, cx, MB_Y + 22, "SKIP", 1, 1);
        else ms_icon(s, ms_icon_of(k), x + 4, MB_Y + 28, MB_W - 8, 7, (on && live) ? ms_phase(s, 24) : 0.0f);
    }
    {   /* the cursor: four corners around the middle one */
        const int x0 = 64 - MB_W / 2 - 2, y0 = MB_Y - 2, x1 = x0 + MB_W + 3, y1 = y0 + MB_H + 3;
        ms_hl(s, x0, y0, 4, 1); ms_vl(s, x0, y0, 4, 1);
        ms_hl(s, x1 - 3, y0, 4, 1); ms_vl(s, x1, y0, 4, 1);
        ms_hl(s, x0, y1, 4, 1); ms_vl(s, x0, y1 - 3, 4, 1);
        ms_hl(s, x1 - 3, y1, 4, 1); ms_vl(s, x1, y1 - 3, 4, 1);
    }
    ms_fill(s, 0, 0, MS_W, 8, 0);
    ms_text(s, 1, 1, m->cut_active ? "CUT" : "CHAIN", 1, 1);
    snprintf(pos, sizeof pos, "%d/%d", m->sel + 1, N_SLOT);
    ms_text(s, 127 - ms_tw(pos, 1), 1, pos, 1, 1);
}

/* the zoomed-in view, drawn aside, copied into a rectangle (nearest pixel) */
static void ms_blit_scaled(MfxScreen* s, int x, int y, int w, int h)
{
    if (w < 1 || h < 1) return;
    for (int j = 0; j < h; j++) {
        int Y = y + j, sy = j * 57 / h;
        if (Y < 0 || Y >= MS_H) continue;
        for (int i = 0; i < w; i++) {
            int X = x + i, sx = i * MS_W / w, b;
            if (X < 0 || X >= MS_W) continue;
            b = (s->full[sy * MS_STRIDE + (sx >> 3)] >> (7 - (sx & 7))) & 1;
            if (b) s->cur[Y * MS_STRIDE + (X >> 3)] |= (uint8_t)(0x80u >> (X & 7));
            else s->cur[Y * MS_STRIDE + (X >> 3)] &= (uint8_t)~(0x80u >> (X & 7));
        }
    }
}

/* page 2: the back of the pedal (BUILD53). On the left the effect stays
   drawn, small; on the right its fine settings, then -- in the screen
   editions -- its three chain lines: CHAIN (in the sound), CYCLE (visited
   by switch 1), LOOPER (follows the looper's cut). Encoder 1 picks the
   line, 2 sets it, 3 takes the effect in or out of the sound. */
#ifdef MFX_SCREEN_ED
#define MS_CHAIN_LINES 3
#else
#define MS_CHAIN_LINES 0
#endif
static int ms_line_on(const Mfx* m, int sl, int line)
{
#ifdef MFX_SCREEN_ED
    return chain_line_on(m, sl, line);
#else
    return line == 0 ? slot_live(m, sl) : slot_visible(m, sl);
#endif
}
static int ms_follows(const Mfx* m, int sl)
{
    return sl >= 0 && sl <= N_FX + 1 && ms_line_on(m, sl, 2) && MS_CHAIN_LINES;
}

/* the tuner's back: every effect, the hidden ones too. This is where a
   hidden effect is called back, since the tuner itself cannot be hidden. */
static void ms_hub(MfxScreen* s, const Mfx* m)
{
    int list[HUB_N], n = 0, sel = 0, top;
    char pos[12];
    for (int k = 0; k < HUB_N; k++) {
#ifdef MFX_ACOUSTIC
        if (k == FX_FUZZ) continue;
#endif
        if (k == m->cfg_fx) sel = n;
        list[n++] = k;
    }
    top = n <= 4 ? 0 : (sel - 1 < 0 ? 0 : (sel - 1 > n - 4 ? n - 4 : sel - 1));
    ms_fill(s, 0, 0, MS_W, MS_H, 0);
    ms_fill(s, 0, 0, MS_W, 9, 1);
    ms_text(s, 2, 2, "ALL EFFECTS", 1, 0);
    snprintf(pos, sizeof pos, "%d/%d", sel + 1, n);
    ms_text(s, 125 - ms_tw(pos, 1), 2, pos, 1, 0);
    ms_text(s, 52, 11, "CYCLE", 1, 1);
    ms_text(s, 82, 11, "CHAIN", 1, 1);
    if (MS_CHAIN_LINES) ms_text(s, 110, 11, "LP", 1, 1);
    for (int r = 0; r < 4 && top + r < n; r++) {
        const int k = list[top + r], y = 19 + r * 9;
        if (k >= N_FX + 2) {                          /* a scene */
            const int q = k - (N_FX + 2);
            char nm[10];
            snprintf(nm, sizeof nm, "SCENE %d", q + 1);
            if (k == N_FX + 2) for (int x = 2; x < 122; x += 2) ms_px(s, x, y - 1, 1);
            ms_text(s, 3, y + 1, nm, 1, 1);
            ms_ctext(s, 61, y + 1, m->pval[P_SCENE_MASK0 + q] >= 511.5f ? "STORED" : "EMPTY", 1, 1);
            ms_ctext(s, 97, y + 1, m->scene_cur == q + 1 ? "PLAYING" : "-", 1, 1);
            if (top + r == sel) ms_invert(s, 1, y, 121, 7);
            continue;
        }
        const int shown = slot_visible(m, k);
        char nm[8] = "";
        ms_cat(nm, ms_slot_short(m, k), 8);
        ms_text(s, 3, y + 1, nm, 1, 1);
        if (!shown) for (int x = 2; x < 3 + ms_tw(nm, 1); x += 2) ms_px(s, x, y + 3, 1);   /* struck through: skipped */
        ms_ctext(s, 61, y + 1, shown ? "SHOWN" : "HIDDEN", 1, 1);
        ms_ctext(s, 91, y + 1, slot_live(m, k) ? "IN" : "OUT", 1, 1);
        if (MS_CHAIN_LINES) ms_ctext(s, 113, y + 1, ms_follows(m, k) ? "L" : "-", 1, 1);
        if (top + r == sel) ms_invert(s, 1, y, 121, 7);
    }
    if (n > 4) {
        int h = 35 * 4 / n; if (h < 4) h = 4;
        ms_vl(s, 125, 19, 35, 1);
        ms_fill(s, 124, 19 + (35 - h) * top / (n - 4), 3, h, 1);
    }
    ms_hl(s, 0, 57, MS_W, 1);
    ms_vl(s, 42, 58, 6, 1); ms_vl(s, 85, 58, 6, 1);
    ms_ctext(s, 21, 59, "CHOOSE", 1, 1);
    ms_ctext(s, 64, 59, m->cfg_fx >= N_FX + 2 ? "SAVE" : "CYCLE", 1, 1);
    ms_ctext(s, 107, 59, m->cfg_fx >= N_FX + 2 ? "LOAD" : "CHAIN", 1, 1);
}

static void ms_page2(MfxScreen* s, const Mfx* m)
{
    static const char* const CL[3] = { "CHAIN", "CYCLE", "LOOPER" };
    static const char* const CV[3][2] = { { "OUT", "IN" }, { "HIDDEN", "SHOWN" }, { "FREE", "FOLLOW" } };
    const int sl = m->sel, nx = extra_count(m), tot = nx + MS_CHAIN_LINES, rows = 4;
    const int on = slot_on(m, sl), live = slot_live(m, sl);
    int sel, top;
    char pos[12];
    if (nx == 0) { ms_hub(s, m); return; }
#ifdef MFX_SCREEN_ED
    sel = back_row_eff(m);
#else
    sel = m->extra_sel_of[sl] % nx;
#endif
    top = tot <= rows ? 0 : (sel - 1 < 0 ? 0 : (sel - 1 > tot - rows ? tot - rows : sel - 1));
    ms_fill(s, 0, 0, MS_W, MS_H, 0);

    /* the effect, small, on the left */
    ms_rrect(s, 0, 0, 33, 55, 1, 2);
    ms_ctextn(s, 16, 4, ms_slot_short(m, sl), 7, 1, 1);
    if (live) ms_led(s, 16, 17, on); else ms_ctext(s, 16, 15, "OUT", 1, 1);
    ms_icon(s, ms_icon_of(sl), 4, 25, 25, 7, (on && live) ? ms_phase(s, 24) : 0.0f);
    if (!slot_visible(m, sl)) { ms_ctext(s, 16, 37, "HIDDEN", 1, 1); ms_invert(s, 2, 36, 29, 7); }
    if (ms_follows(m, sl)) { ms_rect(s, 9, 45, 15, 7, 1); ms_ctext(s, 16, 46, "LP", 1, 1); }

    /* the list on the right */
    ms_fill(s, 35, 0, 93, 9, 1);
    ms_text(s, 38, 2, "PAGE 2", 1, 0);
    snprintf(pos, sizeof pos, "%d/%d", sel + 1, tot);
    ms_text(s, 125 - ms_tw(pos, 1), 2, pos, 1, 0);
    for (int r = 0; r < rows && top + r < tot; r++) {
        const int i = top + r, y = 11 + r * 9;
        char vb[20] = "";
        const char* lab;
        if (i < nx) {
            const ParamSpec* sp = extra_at(m, i);
            const float v = m->pval[sp->port];
            const char* nm = value_name(sp->port, v);
            lab = sp->label;
            if (nm) ms_cat(vb, nm, 20);
            else { char f[9]; p_format(sp, v, f); rtrim(f); ms_cat(vb, f, 20); if (sp->unit[0]) { ms_cat(vb, " ", 20); ms_cat(vb, sp->unit, 20); } }
        } else {
            lab = CL[i - nx];
            ms_cat(vb, CV[i - nx][ms_line_on(m, sl, i - nx) ? 1 : 0], 20);
            if (i == nx && i > 0) for (int x = 36; x < 122; x += 2) ms_px(s, x, y - 1, 1);   /* where the chain begins */
        }
        ms_text(s, 38, y + 1, lab, 1, 1);
        ms_text(s, 121 - ms_tw(vb, 1), y + 1, vb, 1, 1);
        if (i == sel) ms_invert(s, 36, y, 86, 7);
    }
    if (tot > rows) {
        int h = 35 * rows / tot; if (h < 4) h = 4;
        ms_vl(s, 125, 11, 35, 1);
        ms_fill(s, 124, 11 + (35 - h) * top / (tot - rows), 3, h, 1);
    }
    {
        float f = sel < nx ? p_norm(extra_at(m, sel), m->pval[extra_at(m, sel)->port])
                           : (float)ms_line_on(m, sl, sel - nx);
        ms_rect(s, 36, 48, 89, 5, 1);
        ms_fill(s, 37, 49, ms_round(87.0f * f), 3, 1);
    }
    ms_hl(s, 0, 57, MS_W, 1);
    ms_vl(s, 42, 58, 6, 1); ms_vl(s, 85, 58, 6, 1);
    ms_ctext(s, 21, 59, "CHOOSE", 1, 1);
    ms_ctext(s, 64, 59, "VALUE", 1, 1);
    ms_ctext(s, 107, 59, live ? "IN" : "OUT", 1, 1);
}

static int ms_page2_ok(const Mfx* m)
{
#ifdef MFX_SCREEN_ED
    /* the tuner slot has a back too: which effect is in the cycle */
    return m->pair_state == PAIR_OFF && !m->tuner_on && (m->sel == SLOT_TUNER || extra_count(m) > 0);
#else
    return m->pair_state == PAIR_OFF && !m->tuner_on && m->sel != SLOT_TUNER && extra_count(m) > 0;
#endif
}

static void ms_render(MfxScreen* s, const Mfx* m)
{
    memset(s->cur, 0, MS_BYTES);
    s->fb = s->cur;
    s->ox = 0; s->oy = 0; s->cx0 = 0; s->cy0 = 0; s->cx1 = MS_W; s->cy1 = MS_H;

    if (m->pair_state == PAIR_LIVE) {
        ms_body_pair(s, m);
    } else if (s->zoom < 0.999f) {
        /* zoomed out: the chain, and the pedal growing out of it */
        ms_board(s, m);
        if (s->zoom > 0.001f) {
            const float e = ms_ease(s->zoom);
            const int x0 = 64 - MB_W / 2;
            memset(s->full, 0, MS_BYTES);
            s->fb = s->full; s->cy1 = 57;
            ms_body_of(s, m, m->sel);
            s->fb = s->cur; s->cy1 = MS_H;
            {
                int x = ms_round((float)x0 * (1.0f - e)), y = ms_round((float)MB_Y * (1.0f - e));
                int w = ms_round(MB_W + (MS_W - MB_W) * e), h = ms_round(MB_H + (57 - MB_H) * e);
                ms_blit_scaled(s, x, y, w, h);
                if (e < 0.99f) ms_rect(s, x, y, w, h, 1);
            }
        }
        ms_fill(s, 0, 56, MS_W, 8, 0);
    } else if (s->scr_t > 0.0 && s->scr_from >= 0) {
        /* scrolling: the old one leaves, the new one comes in */
        const float e = ms_ease(1.0f - (float)(s->scr_t / MS_SCROLL_S));
        s->cy1 = 57;
        s->ox = ms_round(-(float)s->scr_dir * e * (float)MS_W);
        ms_body_of(s, m, s->scr_from);
        s->ox = ms_round((float)s->scr_dir * (1.0f - e) * (float)MS_W);
        ms_body_of(s, m, m->sel);
        s->ox = 0; s->cy1 = MS_H;
    } else if (s->pg > 0.001f) {
        /* page 2 slides up over the pedal */
        const int d = ms_round(ms_ease(s->pg) * (float)MS_H);
        if (d < MS_H) {                               /* the front, footer and all, going up */
            s->oy = -d;
            ms_body_of(s, m, m->sel);
            ms_footer(s, m);
        }
        s->oy = MS_H - d;                             /* the back, with its own footer */
        ms_page2(s, m);
        s->oy = 0;
        ms_overlays(s, m);
        return;
    } else {
        ms_body_of(s, m, m->sel);
        if (m->sel == SLOT_TUNER && m->pair_state != PAIR_LIVE) { ms_overlays(s, m); return; }  /* its own band */
    }
    ms_overlays(s, m);
    ms_footer(s, m);
}

/* ------------------------------------------------------------ sending --- */

/* the changed 8-line bands, narrowed to byte columns, paid with tokens. A
   band that cannot be paid stays due: the next pass starts with it, so none
   is starved. */
static void ms_flush(MfxScreen* s, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)s->h + 7) / 8;
    uint8_t buf[8 * MS_STRIDE];
    if (nb > MS_H / 8) nb = MS_H / 8;
    for (int i = 0; i < nb; i++) {
        int band = (s->band0 + i) % nb;
        int y0 = band * 8, y1 = y0 + 8, c0 = MS_STRIDE, c1 = -1;
        int bw = ((int)s->w + 7) / 8, stride, cost, width;
        if (y1 > (int)s->h) y1 = (int)s->h;
        if (bw > MS_STRIDE) bw = MS_STRIDE;
        if (mandatory) { c0 = 0; c1 = bw - 1; }
        else for (int y = y0; y < y1; y++)
            for (int c = 0; c < bw; c++)
                if (s->cur[y * MS_STRIDE + c] != s->dev[y * MS_STRIDE + c]) {
                    if (c < c0) c0 = c;
                    if (c > c1) c1 = c;
                }
        if (c1 < 0) continue;
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (double)cost > s->tokens) {
            s->band0 = band;
            s->skipped++;
            return;
        }
        s->tokens -= (double)cost;
        if (s->tokens < 0.0) s->tokens = 0.0;
        for (int y = y0; y < y1; y++)
            memcpy(buf + (y - y0) * stride, s->cur + y * MS_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)s->w) width = (int)s->w - c0 * 8;
        s->draw->draw_bitmap(s->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0,
                             (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (int y = y0; y < y1; y++)
            memcpy(s->dev + y * MS_STRIDE + c0, s->cur + y * MS_STRIDE + c0, (size_t)stride);
        s->sends++;
        s->bytes += (uint32_t)cost;
    }
    s->band0 = 0;
}

/* the clocks and the things the screen notices by itself: an amp change
   (the slide), a page-2 encoder that moved (the banner) */
static void ms_watch(MfxScreen* s, const Mfx* m, double dt, int fresh)
{
    s->clock += dt;
    s->anim += dt;
    while (s->anim >= MS_ANIM_S) { s->anim -= MS_ANIM_S; s->tick++; }
    if (s->msg_t > 0.0) { s->msg_t -= dt; if (s->msg_t < 0.0) s->msg_t = 0.0; }
    if (s->p2_t > 0.0) { s->p2_t -= dt; if (s->p2_t < 0.0) s->p2_t = 0.0; }
    if (s->slide_t > 0.0) { s->slide_t -= dt; if (s->slide_t < 0.0) s->slide_t = 0.0; }

    if (fresh) { s->amp_seen = m->amp_cur; s->slide_t = 0.0; }
    if (m->amp_cur != s->amp_seen) {
        /* which way: the walk forward from the old one meets the new one first? */
        int f = s->amp_seen, steps = 0;
        while (f != m->amp_cur && steps < AMP_ORDER_N) { f = amp_walk(f, 1); steps++; }
        s->slide_dir = (steps <= AMP_ORDER_N / 2) ? 1 : -1;
        s->amp_prev = s->amp_seen;
        s->amp_seen = m->amp_cur;
        s->slide_t = (m->sel == SLOT_AMP) ? MS_SLIDE_S : 0.0;
        s->slide_shown = -1;
    }

    /* page 2: the banner follows the KNOB (its port moving), not the text,
       which also changes when the cursor moves or a sound is picked */
    {
        static const uint32_t EP[3] = { P_ENC4, P_ENC5, P_ENC6 };
        for (int e = 0; e < 3; e++) {
            const float v = *m->port[EP[e]];
            if (!fresh && v != s->p2_last[e] && !m->cpu_show) {
                if (s->p2_t <= 0.0 || e < s->p2_which || s->p2_which == 2) s->p2_which = e;
                s->p2_t = MS_PAGE2_S;
            }
            s->p2_last[e] = v;
        }
        if (m->sel != s->p2_sel) { s->p2_t = 0.0; s->p2_sel = m->sel; }
    }
    /* a page-2 encoder on an effect that has a page 2: the back comes up,
       instead of the banner */
#ifdef MFX_SCREEN_ED
    /* the back follows the plugin's own state (switch 1 held) */
    s->pg_hold = (m->back && ms_page2_ok(m)) ? 1.0 : 0.0;
    s->p2_t = 0.0;
    if (0)
#endif
    if (s->p2_t >= MS_PAGE2_S - 1e-6 && ms_page2_ok(m)) { s->p2_t = 0.0; s->pg_hold = MS_BACK_S; }
    {   /* a hand on encoders 1-3 wants the front: page 2 goes down */
        static const uint32_t FP[3] = { P_ENC1, P_ENC2, P_ENC3 };
        for (int e = 0; e < 3; e++) {
            const float v = *m->port[FP[e]];
#ifndef MFX_SCREEN_ED
            if (!fresh && v != s->p1_last[e]) s->pg_hold = 0.0;
#endif
            s->p1_last[e] = v;
        }
    }
#ifndef MFX_SCREEN_ED
    if (s->pg_hold > 0.0) { s->pg_hold -= dt; if (!ms_page2_ok(m)) s->pg_hold = 0.0; }
#endif
    if (s->pg_hold > 0.0) { s->pg += (float)(dt / MS_BACK_MOVE); if (s->pg > 1.0f) s->pg = 1.0f; }
    else { s->pg -= (float)(dt / MS_BACK_MOVE); if (s->pg < 0.0f) s->pg = 0.0f; }

    /* the cursor moved: zoom out and glide, or scroll, or nothing */
    if (fresh) { s->nav_seen = m->sel; s->zoom = 1.0f; s->zoom_to = 1; s->cam = (float)m->sel; s->scr_t = 0.0; s->pg = 0.0f; s->pg_hold = 0.0; }
    if (m->sel != s->nav_seen) {
        const int from = s->nav_seen, style = ms_nav_style(m);
        s->nav_seen = m->sel;
        s->pg = 0.0f;
#ifndef MFX_SCREEN_ED
        s->pg_hold = 0.0;
#endif
        if (m->tuner_on || m->pair_state != PAIR_OFF || style == NAV_DIRECT) {
            s->zoom = 1.0f; s->zoom_to = 1; s->cam = (float)m->sel; s->scr_t = 0.0;
        } else if (style == NAV_ZOOM) {
            if (s->zoom >= 0.999f) s->cam = (float)from;      /* the glide starts from where we were */
            s->zoom = 0.0f; s->zoom_to = 0;                   /* stepping back costs one picture */
            s->nav_rest = 0.0;
        } else {
            s->zoom = 1.0f; s->zoom_to = 1; s->cam = (float)m->sel;
            s->scr_from = from;
            s->scr_dir = (slot_step(m, from, 1) == m->sel) ? 1 : -1;
            s->scr_t = MS_SCROLL_S;
        }
    }
    s->nav_rest += dt;
    if (s->zoom_to == 0 && s->nav_rest >= MS_ZOOM_WAIT) s->zoom_to = 1;
    if (s->zoom_to == 1 && s->zoom < 1.0f) { s->zoom += (float)(dt / MS_ZOOM_S); if (s->zoom > 1.0f) s->zoom = 1.0f; }
    {   /* the camera glides to the cursor */
        float d = (float)m->sel - s->cam, k = (float)(dt * 9.0);
        if (k > 1.0f) k = 1.0f;
        s->cam += d * k;
        if (d < 0.03f && d > -0.03f) s->cam = (float)m->sel;
    }
    if (s->scr_t > 0.0) { s->scr_t -= dt; if (s->scr_t < 0.0) s->scr_t = 0.0; }
}

static int ms_moving(const MfxScreen* s, const Mfx* m)
{
    return s->slide_t > 0.0 || s->scr_t > 0.0 || (s->zoom > 0.0f && s->zoom < 1.0f)
        || (s->zoom < 1.0f && s->cam != (float)m->sel)
        || (s->pg > 0.0f && s->pg < 1.0f);
}

/* From run(), every block. A new handle = a new showing: everything must
   be drawn again, and it is HERE that we learn it, not in widget_shown(),
   so that the picture and its copy are only ever touched by run(). */
static void ms_tick(MfxScreen* s, const Mfx* m, double dt)
{
    ALABS_HMI_Widget wh;
    int fresh = 0;
    if (!s->draw) return;
    wh = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (!wh) { s->last = NULL; return; }
    if (wh != s->last) {
        s->last = wh;
        s->w = s->pw; s->h = s->ph;
        memset(s->dev, 0, MS_BYTES);
        s->virgin = 1;
        s->band0 = 0;
        fresh = 1;
    }
    ms_watch(s, m, dt, fresh);
    s->move_since += dt;

    s->tokens += dt * MS_RATE_BPS;
    if (s->tokens > MS_BUCKET) s->tokens = MS_BUCKET;
    s->since += dt;
    if (s->since < MS_PERIOD_S && !s->virgin) return;
    if (ms_moving(s, m) && !s->virgin && s->move_since < MS_MOVE_S) {
        /* while it moves, fewer pictures: each one gets the time to arrive */
        ms_flush(s, wh, 0); s->since = 0.0; return;
    }
    s->move_since = 0.0;
    s->since = 0.0;

    ms_render(s, m);
    s->frames++;
    ms_flush(s, wh, s->virgin);
    s->virgin = 0;
}

#endif /* MFX_SCREEN_H */

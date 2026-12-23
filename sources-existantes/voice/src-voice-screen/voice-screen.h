/* VOICE SCREEN -- the drawn screen (BUILD1).

   Two fullscreen widgets (ahw:fullscreen, Mono1, 128 x 64), one per page
   of the pedal, drawn by the plugin from its own state, the way MFX Screen
   and TRIO ECRAN do it. It is voice-screen-maquette.html (maquette 2) in C:

     page 1 EFFECTS  the chain of the seven blocks as pictograms along the
                     top (lit = on, dithered = off, the pointed one framed),
                     the pointed effect's settings as a list (encoder 1
                     walks it, encoder 2 turns the one in inverse), its DOSE
                     as a wide bar at the bottom (encoder 3), and on the
                     right a drawing of the effect that moves with the voice
     page 2 SOUNDS   the program in force in big letters, the USER slot in a
                     badge, the strip's state line (gate OPEN/SHUT, comp
                     reduction, notches), the parameter list (encoder 2
                     walks, encoder 3 turns), GR and OUT meters; the program
                     list by family while encoder 1 turns; the name editor
                     with the whole alphabet on screen
     footer          what the two switches do, the pressed one inverted

   Everything comes from the same state as the firmware text (paint()), so
   the two cannot contradict each other. Included from voice.c before run().
   No libm, no allocation, bounded loops.

   Sending: TRIO's. The wanted picture is compared with the one the device
   already has; only the changed 8-line bands go, narrowed to byte columns,
   paid with tokens; the first frame of a showing goes whole. */

#ifndef VOICE_SCREEN_H
#define VOICE_SCREEN_H

#include "ms_font.inc"

/* ------------------------------------------------------------ maths ----- */

static inline int vs_round(float x) { return (int)(x >= 0.0f ? x + 0.5f : x - 0.5f); }
static inline float vs_sin(float turns) { return lfo_sin(turns); }
static inline float vs_cos(float turns) { return lfo_sin(turns + 0.25f); }
static inline float vs_clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

/* ------------------------------------------------------------ pixels ---- */

static void vs_px(VoiceScreen* s, int x, int y, int ink)
{
    uint8_t* b;
    uint8_t m;
    x += s->ox; y += s->oy;
    if (x < s->cx0 || y < s->cy0 || x >= s->cx1 || y >= s->cy1) return;
    b = &s->fb[y * VS_STRIDE + (x >> 3)];
    m = (uint8_t)(0x80u >> (x & 7));
    if (ink) *b |= m; else *b &= (uint8_t)~m;
}
static void vs_fill(VoiceScreen* s, int x, int y, int w, int h, int ink)
{
    if (w <= 0 || h <= 0 || w > 2 * VS_W || h > 2 * VS_H) return;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) vs_px(s, x + i, y + j, ink);
}
static void vs_hl(VoiceScreen* s, int x, int y, int w, int ink)
{ for (int i = 0; i < w && i < 2 * VS_W; i++) vs_px(s, x + i, y, ink); }
static void vs_vl(VoiceScreen* s, int x, int y, int h, int ink)
{ for (int j = 0; j < h && j < 2 * VS_H; j++) vs_px(s, x, y + j, ink); }
static void vs_rect(VoiceScreen* s, int x, int y, int w, int h, int ink)
{
    if (w <= 0 || h <= 0) return;
    vs_hl(s, x, y, w, ink); vs_hl(s, x, y + h - 1, w, ink);
    vs_vl(s, x, y, h, ink); vs_vl(s, x + w - 1, y, h, ink);
}
static void vs_rrect(VoiceScreen* s, int x, int y, int w, int h, int ink, int r)
{
    vs_hl(s, x + r, y, w - 2 * r, ink); vs_hl(s, x + r, y + h - 1, w - 2 * r, ink);
    vs_vl(s, x, y + r, h - 2 * r, ink); vs_vl(s, x + w - 1, y + r, h - 2 * r, ink);
    for (int k = 1; k < r; k++) {
        vs_px(s, x + r - k, y + k, ink);         vs_px(s, x + w - 1 - r + k, y + k, ink);
        vs_px(s, x + r - k, y + h - 1 - k, ink); vs_px(s, x + w - 1 - r + k, y + h - 1 - k, ink);
    }
}
/* dither: every other pixel off, the look of a block that is OFF */
static void vs_ghost(VoiceScreen* s, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0 || w > 2 * VS_W || h > 2 * VS_H) return;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
        if ((i + j) & 1) vs_px(s, x + i, y + j, 0);
}
__attribute__((unused)) static void vs_line(VoiceScreen* s, int x0, int y0, int x1, int y1, int ink)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (int n = 0; n < 512; n++) {
        int e2;
        vs_px(s, x0, y0, ink);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static void vs_circle(VoiceScreen* s, int cx, int cy, int r, int ink)
{
    int x = r, y = 0, e = 1 - r;
    if (r < 1) { vs_px(s, cx, cy, ink); return; }
    while (x >= y) {
        vs_px(s, cx + x, cy + y, ink); vs_px(s, cx + y, cy + x, ink);
        vs_px(s, cx - y, cy + x, ink); vs_px(s, cx - x, cy + y, ink);
        vs_px(s, cx - x, cy - y, ink); vs_px(s, cx - y, cy - x, ink);
        vs_px(s, cx + y, cy - x, ink); vs_px(s, cx + x, cy - y, ink);
        y++;
        if (e < 0) e += 2 * y + 1;
        else { x--; e += 2 * (y - x) + 1; }
    }
}
static void vs_disc(VoiceScreen* s, int cx, int cy, int r, int ink)
{
    const int lim = r * r + (r * 3) / 5;
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++)
        if (x * x + y * y <= lim) vs_px(s, cx + x, cy + y, ink);
}
/* the upper half of a circle, for the reverb's rings */
static void vs_arc_top(VoiceScreen* s, int cx, int cy, int r, int ink)
{
    int x = r, y = 0, e = 1 - r;
    if (r < 1) { vs_px(s, cx, cy, ink); return; }
    while (x >= y) {
        vs_px(s, cx + x, cy - y, ink); vs_px(s, cx + y, cy - x, ink);
        vs_px(s, cx - y, cy - x, ink); vs_px(s, cx - x, cy - y, ink);
        y++;
        if (e < 0) e += 2 * y + 1;
        else { x--; e += 2 * (y - x) + 1; }
    }
}

/* ------------------------------------------------------------ text ------ */

static int vs_len(const char* t) { int n = 0; while (t && t[n] && n < 40) n++; return n; }
static int vs_tw(const char* t, int k) { int n = vs_len(t); return n ? (n * 4 - 1) * k : 0; }
static int vs_text(VoiceScreen* s, int x, int y, const char* t, int k, int ink)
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
                if (g[r] & (4u >> q)) vs_fill(s, x + q * k, y + r * k, k, k, ink);
        x += 4 * k;
    }
    return x;
}
static void vs_ctext(VoiceScreen* s, int cx, int y, const char* t, int k, int ink)
{ vs_text(s, cx - vs_tw(t, k) / 2, y, t, k, ink); }
static void vs_rtext(VoiceScreen* s, int rx, int y, const char* t, int k, int ink)
{ vs_text(s, rx - vs_tw(t, k), y, t, k, ink); }
static void vs_cat(char* d, const char* a, int cap)
{
    int n = vs_len(d);
    for (int i = 0; a && a[i] && n < cap - 1; i++) d[n++] = a[i];
    d[n] = 0;
}
/* at most n characters */
static void vs_cut(char* d, const char* a, int n, int cap)
{
    int i = 0;
    if (n > cap - 1) n = cap - 1;
    for (; a && a[i] && i < n; i++) d[i] = a[i];
    d[i] = 0;
}

/* ------------------------------------------------------------ values ---- */

/* the text of a control, as the firmware screen would say it */
static void vs_value_text(const Voice* v, int ctl, char* buf, int cap)
{
    const int col = program_col[ctl];
    char num[16];
    buf[0] = 0;
    if (ctl < 0 || ctl >= (int)CTL_COUNT) return;
    if (ctl == CTL_VOICES) { write_int(num, sizeof(num), (int)(param_read(v, ctl) + 0.5f)); vs_cat(buf, num, cap); return; }
    if (col < 0) {
        const float x = param_read(v, ctl);
        if (x > 0.0f && ctl_spec[ctl].min < 0.0f) vs_cat(buf, "+", cap);
        write_value(num, sizeof(num), x, 0); vs_cat(buf, num, cap);
        if (ctl == CTL_IN_GAIN || ctl == CTL_OUTPUT) vs_cat(buf, "DB", cap);
        return;
    }
    {
        const ParamSpec* ps = &param_spec[col];
        const float x = param_read(v, ctl);
        if (ctl_spec[ctl].min < 0.0f && x > 0.0f) vs_cat(buf, "+", cap);
        write_value(num, sizeof(num), x, ps->dec);
        vs_cat(buf, num, cap);
        if (ps->unit && ps->unit[0]) vs_cat(buf, ps->unit, cap);
    }
}
static const char* vs_param_name(int ctl)
{
    const int col = (ctl >= 0 && ctl < (int)CTL_COUNT) ? program_col[ctl] : -1;
    if (col >= 0) return param_spec[col].name;
    switch (ctl) {
    case CTL_IN_GAIN: return "IN GAIN";
    case CTL_OUTPUT:  return "OUTPUT";
    case CTL_CYCLE:   return "CYCLE";
    default:          return ctl_spec[ctl].symbol;
    }
}
static float vs_frac(const Voice* v, int ctl)
{
    const float lo = ctl_spec[ctl].min, hi = ctl_spec[ctl].max;
    if (hi <= lo) return 0.0f;
    return vs_clamp01((param_read(v, ctl) - lo) / (hi - lo));
}

/* ------------------------------------------------------------ page 1 ---- */

/* The DOSE of each effect (encoder 3), and the rest of its settings in the
   order encoder 1 walks them. CTL_COUNT ends a row. */
static const uint8_t vs_dose[FX_N] = {
    CTL_DOUBLER, CTL_HARM_MIX, CTL_PITCH_MIX, CTL_GRILLE_MIX, CTL_MOD, CTL_DELAY_MIX, CTL_REVERB_MIX
};
#define VS_ROWS 6
static const uint8_t vs_rows[FX_N][VS_ROWS] = {
    { CTL_SPREAD, CTL_VOICES, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT },
    { CTL_HARM_1, CTL_HARM_2, CTL_HARM_3, CTL_HARM_4, CTL_HARM_SPREAD, CTL_COUNT },
    { CTL_PITCH, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT },
    { CTL_GRILLE_WIDTH, CTL_GRILLE_BUZZ, CTL_GRILLE_TONE, CTL_GRILLE_GATE, CTL_COUNT, CTL_COUNT },
    { CTL_MOD_SPEED, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT },
    { CTL_DELAY_TIME, CTL_DELAY_REPEATS, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT },
    { CTL_REVERB, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT, CTL_COUNT },
};
/* short names for the list: seven characters, the effect already says the rest */
static const char* const vs_row_label[FX_N][VS_ROWS] = {
    { "SPREAD", "VOICES", "", "", "", "" },
    { "VOICE 1", "VOICE 2", "VOICE 3", "VOICE 4", "SPREAD", "" },
    { "SEMI", "", "", "", "", "" },
    { "WIDTH", "BUZZ", "TONE", "GATE", "", "" },
    { "SPEED", "", "", "", "", "" },
    { "TIME", "REPEATS", "", "", "", "" },
    { "TAIL", "", "", "", "", "" },
};
static const char* const vs_dose_label[FX_N] = { "AMOUNT", "MIX", "MIX", "MIX", "DEPTH", "MIX", "MIX" };
/* the lock of each effect, in FX order (DOUBLE HARM PITCH GRILLE MOD DELAY REVERB) */
static const int8_t vs_fx_lock[FX_N] = { 7, 6, 5, 12, 8, 10, 11 };
static int vs_lockopt(const Voice* v) { return ctl_read(v, CTL_LOCK_FOOT) > 0.5f; }

static const char* const vs_pad[7] = { ".##.", "#..#", "#..#", "####", "####", "##.#", "####" };
static void vs_padlock(VoiceScreen* s, int x, int y, int ink)
{
    for (int j = 0; j < 7; j++) for (int i = 0; i < 4; i++)
        if (vs_pad[j][i] == '#') vs_px(s, x + i, y + j, ink);
}

/* page 2: the five blocks of the strip */
enum { VB_SON = 0, VB_IN, VB_DYN, VB_EQ, VB_OUT, VB_N };
static const uint16_t vs_strip_bmp[VB_N][12] = {
    { 0x000, 0xDFF, 0x000, 0x000, 0xDFF, 0x000, 0x000, 0xDFF, 0x000, 0x000, 0xDFF, 0x000 }, /* SON */
    { 0x0F0, 0x1F8, 0x1F8, 0x1F8, 0x1F8, 0x0F0, 0x204, 0x204, 0x198, 0x060, 0x060, 0x1F8 }, /* IN */
    { 0x040, 0x040, 0x1F0, 0x0E0, 0x040, 0xFFF, 0xFFF, 0x040, 0x0E0, 0x1F0, 0x040, 0x040 }, /* DYN */
    { 0x222, 0x272, 0x272, 0x222, 0x722, 0x727, 0x227, 0x222, 0x222, 0x222, 0x222, 0x000 }, /* EQ */
    { 0x020, 0x060, 0x0E4, 0xFE2, 0xFE9, 0xFE9, 0xFE9, 0xFE2, 0x0E4, 0x060, 0x020, 0x000 }, /* OUT */
};
static const char* const vs_block_name[VB_N] = { "SON", "IN", "DYN", "EQ", "OUT" };
/* a line of page 2: kind 0 = PROGRAM, 1 = NAME, 2 = a control, 3 = a lock */
typedef struct { uint8_t kind, block; int16_t arg; const char* label; } VsRow;
static const VsRow vs_rows2_all[] = {
    { 0, VB_SON, 0, "PROGRAM" },
    { 1, VB_SON, 0, "NAME" },
    { 2, VB_IN,  CTL_IN_GAIN, "IN GAIN" },
    { 2, VB_IN,  CTL_LOW_CUT, "LOW CUT" },
    { 2, VB_IN,  CTL_GATE, "GATE" },
    { 3, VB_IN,  0, "LOCK GATE" },
    { 2, VB_DYN, CTL_COMP, "COMP" },
    { 2, VB_DYN, CTL_COMP_LEVEL, "COMP LVL" },
    { 2, VB_DYN, CTL_DE_ESS, "DE-ESS" },
    { 2, VB_DYN, CTL_DE_ESS_FREQ, "SS FREQ" },
    { 3, VB_DYN, 1, "LOCK COMP" },
    { 3, VB_DYN, 2, "LOCK DE-ESS" },
    { 2, VB_EQ,  CTL_BODY, "BODY" },
    { 2, VB_EQ,  CTL_MID_FREQ, "MID HZ" },
    { 2, VB_EQ,  CTL_PRESENCE, "PRESENCE" },
    { 2, VB_EQ,  CTL_AIR, "AIR" },
    { 3, VB_EQ,  3, "LOCK EQ" },
    { 2, VB_OUT, CTL_DRIVE, "DRIVE" },
    { 2, VB_OUT, CTL_FEEDBACK, "NO HOWL" },
    { 3, VB_OUT, 4, "LOCK DRIVE" },
    { 3, VB_OUT, 9, "LOCK HOWL" },
};
#define VS_ROWS2_MAX ((int)(sizeof(vs_rows2_all) / sizeof(vs_rows2_all[0])))
/* the lines shown now (the locks only with the option) */
static int vs_rows2(const Voice* v, const VsRow** out)
{
    const int opt = vs_lockopt(v);
    int n = 0;
    for (int i = 0; i < VS_ROWS2_MAX; i++)
        if (vs_rows2_all[i].kind != 3 || opt) out[n++] = &vs_rows2_all[i];
    return n;
}
static int vs_block_locked(const Voice* v, int b)
{
    for (int i = 0; i < VS_ROWS2_MAX; i++)
        if (vs_rows2_all[i].kind == 3 && vs_rows2_all[i].block == b && lock_on(v, vs_rows2_all[i].arg)) return 1;
    return 0;
}
/* one detent of a control */
static float vs_step(int ctl)
{
    const int col = program_col[ctl];
    if (col >= 0 && param_spec[col].step > 0.0f) return param_spec[col].step;
    return (ctl_spec[ctl].max - ctl_spec[ctl].min) / 120.0f;
}

static int vs_nrows(int fx)
{
    int n = 0;
    while (n < VS_ROWS && vs_rows[fx][n] < CTL_COUNT) n++;
    return n;
}
static int vs_nrows1(const Voice* v, int fx) { return vs_nrows(fx) + (vs_lockopt(v) ? 1 : 0); }
static int vs_sel_of(const VoiceScreen* s, int fx)
{
    const int n = vs_nrows(fx) + 1;   /* the lock line may be pointed at */
    int k = s->sel[fx];
    if (k < 0) k = 0;
    if (k >= n) k = n - 1;
    return k;
}

/* the pictograms. Each draws in the box x,y,w,h; a = 0..1 the voice now;
   big = the animated version on the right of page 1 */
__attribute__((unused)) static void vs_icon(VoiceScreen* s, int fx, int x, int y, int w, int h, float a, int big)
{
    const float t = (float)s->clock;
    switch (fx) {
    case FX_DOUBLE: {               /* two voices: two waves, a little apart */
        const float cy = (float)y + (float)h * 0.5f;
        const float amp = ((float)h * 0.5f - 1.0f) * (big ? 0.4f + 0.6f * a : 0.9f);
        const float ph = big ? t * 0.64f : 0.0f;
        for (int i = 0; i < w; i++) {
            const float u = (float)i / (float)w * (big ? 2.0f : 1.5f);
            vs_px(s, x + i, vs_round(cy + vs_sin(u + ph) * amp), 1);
            vs_px(s, x + i, vs_round(cy + vs_sin(u + ph + 0.14f) * amp * 0.8f), 1);
        }
        break;
    }
    case FX_HARM: {                 /* a chord: three bars, a staircase */
        const int n = 3, bw = (w * 45) / 100 < 3 ? 3 : (w * 45) / 100;
        const int sx = (w - bw) / (n - 1);
        for (int i = 0; i < n; i++) {
            const int ph = big ? vs_round(vs_sin(t * 0.48f + (float)i * 0.21f) * a * 2.0f) : 0;
            const int yy = y + h - 1 - (i * (h - 1)) / (n - 1) + ph;
            vs_fill(s, x + i * sx, yy - (big ? 1 : 0), bw, big ? 2 : 1, 1);
            if (big) vs_px(s, x + i * sx + bw, yy - 1, 1);
        }
        break;
    }
    case FX_PITCH: {                /* a wave stretched, and an up/down arrow */
        const float cy = (float)y + (float)h * 0.5f, amp = (float)h * 0.5f - 1.0f;
        const int aw = big ? 5 : 3, ww = w - aw - 1;
        const float k = big ? 1.0f + 0.8f * vs_sin(t * 0.32f) : 1.0f;
        const int ax = x + w - 1 - (aw >> 1);
        for (int i = 0; i < ww; i++) {
            const float u = (float)i / (float)ww * k * 1.5f;
            vs_px(s, x + i, vs_round(cy + vs_sin(u) * amp * (big ? 0.5f + 0.5f * a : 1.0f)), 1);
        }
        vs_vl(s, ax, y, h, 1);
        for (int q = 1; q <= (aw >> 1); q++) {
            vs_px(s, ax - q, y + q, 1); vs_px(s, ax + q, y + q, 1);
            vs_px(s, ax - q, y + h - 1 - q, 1); vs_px(s, ax + q, y + h - 1 - q, 1);
        }
        break;
    }
    case FX_GRILLE: {               /* the grille of the Hygiaphone: a disc, holed */
        const int cx = x + w / 2, cy = y + h / 2;
        const int r = (w < h ? w : h) / 2;
        const int step = big ? 3 : 2;
        vs_circle(s, cx, cy, r, 1);
        if (big) vs_circle(s, cx, cy, r - 1, 1);
        for (int j = -r; j <= r; j += step) for (int i = -r; i <= r; i += step) {
            if (i * i + j * j < (r - 1) * (r - 1)) {
                const int buzz = big && a > 0.3f && (((s->tick + i + j) & 3) == 0);
                if (!buzz) vs_px(s, cx + i, cy + j, 1);
            }
        }
        break;
    }
    case FX_MOD: {                  /* chorus: a sine that wobbles */
        const float cy = (float)y + (float)h * 0.5f, amp = (float)h * 0.5f - 1.0f;
        const float m = big ? vs_sin(t * 0.4f) * 0.5f : 0.3f;
        for (int i = 0; i < w; i++) {
            const float u = (float)i / (float)w;
            vs_px(s, x + i, vs_round(cy + vs_sin(u * 2.0f + m * 0.5f) * amp * (0.6f + 0.4f * vs_sin(u + t * 0.32f))), 1);
        }
        break;
    }
    case FX_DELAY: {                /* echoes: bars that die away, and walk in big */
        const int n = big ? 5 : 4;
        const float ph = big ? (t * 1.6f - (float)(int)(t * 1.6f)) : 0.0f;
        for (int i = 0; i < n; i++) {
            const float f = ((float)i + ph) / (float)n;
            int hh = vs_round((float)(h - 1) * (1.0f - f) * (big ? 0.5f + 0.5f * a : 1.0f));
            const int bx = x + vs_round(f * (float)w);
            if (hh < 1) hh = 1;
            if (bx < x + w) vs_fill(s, bx, y + h - hh, 2, hh, 1);
        }
        break;
    }
    default: {                      /* reverb: a room, rings that widen */
        const int cx = x + w / 2, cy = y + h - 1;
        const int R = ((w / 2) < h ? (w / 2) : h) - 1;
        if (big) {
            for (int k = 0; k < 3; k++) {
                const float u = t * 0.7f + (float)k / 3.0f;
                const int r = vs_round((u - (float)(int)u) * (float)R);
                if (r > 1) vs_arc_top(s, cx, cy, r, 1);
            }
            vs_disc(s, cx, cy, 1, 1);
        } else {
            vs_px(s, cx, cy - 1, 1);
            vs_arc_top(s, cx, cy, 3, 1);
            vs_arc_top(s, cx, cy, (R * 2) / 3, 1);
            vs_arc_top(s, cx, cy, R, 1);
        }
        break;
    }
    }
}

/* the seven icons, 12 x 12, chosen by Remy on the two sheets of 2026-11-05
   (DOUBLE two singers, HARMONY three tied notes, PITCH note and arrow,
   GRILLE megaphone, MOD wave and its dotted copy, DELAY dying bars,
   REVERB rings). One row = 12 bits, bit 11 = left. */
static const uint16_t vs_icon_bmp[FX_N][12] = {
    { 0x000, 0x30C, 0x79E, 0x79E, 0x30C, 0x000, 0x79E, 0xFDF, 0xFDF, 0xFDF, 0xFFF, 0x000 }, /* DOUBLE */
    { 0x3FF, 0x211, 0x211, 0x211, 0x213, 0x237, 0x276, 0x260, 0x600, 0xE00, 0x400, 0x000 }, /* HARMONY */
    { 0x0C4, 0x0CE, 0x0DF, 0x0C4, 0x0C4, 0x0C4, 0x0C4, 0x3C4, 0x7C4, 0x7C0, 0x380, 0x000 }, /* PITCH */
    { 0x008, 0x018, 0x038, 0x3F8, 0x7FA, 0x7FA, 0x7FA, 0x3F8, 0x1B8, 0x198, 0x1C8, 0x000 }, /* GRILLE */
    { 0x000, 0x300, 0x780, 0xCC3, 0x866, 0x03C, 0x018, 0x000, 0x300, 0x484, 0x849, 0x030 }, /* MOD */
    { 0xC00, 0xC00, 0xCC0, 0xCC0, 0xCCC, 0xCCC, 0xCCD, 0xCCD, 0xCCD, 0xCCD, 0xCCD, 0x000 }, /* DELAY */
    { 0x1F8, 0x204, 0x4F2, 0x909, 0xA65, 0xAF5, 0xAF5, 0xA65, 0x909, 0x4F2, 0x204, 0x1F8 }, /* REVERB */
};
static void vs_bmp(VoiceScreen* s, int x, int y, const uint16_t* rows, int ink)
{
    for (int j = 0; j < 12; j++) for (int i = 0; i < 12; i++)
        if (rows[j] & (0x800u >> i)) vs_px(s, x + i, y + j, ink);
}

/* the chain: seven icons. ON = filled cartouche with the icon cut out,
   OFF = the icon alone, the pointed one framed. Band 0..16, line at 17. */
static void vs_chain(VoiceScreen* s, const Voice* v)
{
    const int n = (int)FX_N, cw = 18, x0 = (VS_W - n * cw) / 2;
    for (int i = 0; i < n; i++) {
        const int x = x0 + i * cw, on = v->sw_state[fx_switch[i]];
        if (on) vs_fill(s, x + 2, 1, 14, 14, 1);
        vs_bmp(s, x + 3, 2, vs_icon_bmp[i], !on);
        if (vs_lockopt(v) && lock_on(v, vs_fx_lock[i])) { vs_fill(s, x + 11, 8, 6, 9, 0); vs_padlock(s, x + 12, 9, 1); }
        if (i == v->fx_point) vs_rrect(s, x, 0, cw, 16, 1, 2);
    }
    vs_hl(s, 0, 17, VS_W, 1);
}

/* the body of one effect: list, dose, drawing. Drawn between y 14 and 52. */
static void vs_body(VoiceScreen* s, const Voice* v, int fx, float a)
{
    const int n = vs_nrows1(v, fx);
    int sel = vs_sel_of(s, fx);
    int first;
    char buf[20];
    (void)a;
    if (sel >= n) sel = n - 1;
    first = sel - 1;
    if (first > n - 3) first = n - 3;
    if (first < 0) first = 0;
    for (int i = 0; i < 3; i++) {
        const int idx = first + i, y = 19 + i * 8;
        int ctl, on;
        if (idx >= n) continue;
        on = (idx == sel);
        if (idx == vs_nrows(fx)) {           /* the LOCK line */
            if (on) vs_fill(s, 0, y - 1, VS_W, 8, 1);
            vs_padlock(s, 2, y - 1, !on);
            vs_text(s, 9, y, "LOCK", 1, !on);
            vs_rtext(s, 126, y, lock_on(v, vs_fx_lock[fx]) ? "MINE" : "PROGRAM", 1, !on);
            continue;
        }
        ctl = vs_rows[fx][idx];
        if (on) vs_fill(s, 0, y - 1, VS_W, 8, 1);
        vs_text(s, 2, y, vs_row_label[fx][idx], 1, !on);
        vs_rect(s, 38, y, 50, 5, !on);
        vs_fill(s, 39, y + 1, vs_round(48.0f * vs_frac(v, ctl)), 3, !on);
        vs_value_text(v, ctl, buf, sizeof(buf));
        vs_rtext(s, 126, y, buf, 1, !on);
    }
    if (n > 3) {                     /* more rows than shown: where we are */
        buf[0] = (char)('1' + sel); buf[1] = '/'; buf[2] = (char)('0' + n); buf[3] = 0;
        vs_rtext(s, 126, 45, buf, 1, 1);
    }
    {                                /* the dose: encoder 3 */
        const int ctl = vs_dose[fx], y = 44;
        vs_text(s, 2, y + 1, vs_dose_label[fx], 1, 1);
        vs_rect(s, 30, y, 58, 7, 1);
        vs_fill(s, 31, y + 1, vs_round(56.0f * vs_frac(v, ctl)), 5, 1);
        vs_value_text(v, ctl, buf, sizeof(buf));
        vs_rtext(s, n > 3 ? 108 : 126, y + 1, buf, 1, 1);
    }
}

/* the switches: big letters (k = 2, ten rows: the whole band), inverted
   when the thing the switch stands for is active, or while it is held */
static void vs_footer(VoiceScreen* s, const char* l, const char* r, int lit_l, int lit_r)
{
    vs_hl(s, 0, 53, VS_W, 1);
    if (lit_l) vs_fill(s, 0, 54, 63, 10, 1);
    if (lit_r) vs_fill(s, 65, 54, 63, 10, 1);
    /* the firmware's own switch font: 3x5, size 1, centred in the band */
    vs_ctext(s, 31, 57, l, 1, !lit_l);
    vs_ctext(s, 96, 57, r, 1, !lit_r);
    vs_vl(s, 64, 54, 10, 1);
}

static void vs_page_fx(VoiceScreen* s, const Voice* v)
{
    const float a = vs_clamp01(v->meter * 1.4f);
    const int fx = v->fx_point;
    char l[14], r[14];
    vs_chain(s, v);
    if (v->tap_mode) {
        const float ms = v->tap_active ? v->tap_ms : v->knob_ms_prev;
        const int ims = (int)(ms + 0.5f);
        char num[12];
        const float beat = (ms > 1.0f) ? (float)(s->clock * 1000.0 / (double)ms) : 0.0f;
        const float b = beat - (float)(int)beat;
        vs_ctext(s, 64, 20, "TEMPO", 1, 1);
        write_int(num, sizeof(num), ims);
        vs_ctext(s, 64, 27, num, 3, 1);
        write_int(num, sizeof(num), ims > 0 ? 60000 / ims : 0);
        vs_cat(num, " BPM", sizeof(num));
        vs_ctext(s, 64, 44, num, 1, 1);
        if (b < 0.15f) vs_disc(s, 6, 47, 3, 1); else vs_circle(s, 6, 47, 3, 1);
        vs_footer(s, "EXIT", "TAP", v->nav_was, v->validate_prev || b < 0.08f);
        return;
    }
    if (s->slide_t > 0.0 && s->slide_from >= 0 && s->slide_from != fx) {
        const int d = vs_round((1.0f - (float)(s->slide_t / VS_SLIDE_S)) * (float)VS_W) * s->slide_dir;
        s->cy0 = 18; s->cy1 = 53;
        s->ox = -d;                       vs_body(s, v, s->slide_from, a);
        s->ox = VS_W * s->slide_dir - d;  vs_body(s, v, fx, a);
        s->ox = 0; s->cy0 = 0; s->cy1 = VS_H;
    } else {
        vs_body(s, v, fx, a);
    }
    if (v->nav_was && v->nav_done) copy_bounded(l, sizeof(l), "PREV");
    else                           copy_bounded(l, sizeof(l), "NAV");
    vs_cut(r, fx_name[fx], 7, sizeof(r));
    vs_footer(s, l, r, v->nav_was, v->sw_state[fx_switch[fx]] || v->validate_prev);
    if (!v->fx_state) {
        vs_fill(s, 40, 24, 48, 11, 0); vs_rect(s, 40, 24, 48, 11, 1);
        vs_ctext(s, 64, 27, "FX OFF", 1, 1);
    }
}

/* ------------------------------------------------------------ page 2 ---- */

/* the families of the program list, by index of program_name */
static const char* vs_family(int prog)
{
    if (prog <= 0)  return "-";
    if (prog <= 7)  return "SOLO";
    if (prog <= 18) return "SING";
    if (prog <= 29) return "DOUBLE";
    if (prog <= 38) return "OTHER";
    if (prog <= 42) return "HARMO";
    if (prog <= 47) return "GRILLE";
    if (prog <= 60) return "ECHO";
    if (prog <= 72) return "INSTR";
    return "USER";
}

__attribute__((unused)) static void vs_editor(VoiceScreen* s, const Voice* v)
{
    char pad[NAME_LEN + 1];
    const int cur = v->page_letter;
    name_pad(pad, v->page_buf);
    for (int i = 0; i < NAME_LEN; i++) {
        const int x = 4 + i * 9;
        const char c[2] = { pad[i], 0 };
        vs_text(s, x, 25, c, 2, 1);
        if (i == v->page_pos && ((s->tick >> 2) & 1)) vs_hl(s, x, 35, 7, 1);
    }
    vs_rtext(s, 126, 25, "<NO", 1, 1);
    vs_rtext(s, 126, 31, "YES>", 1, 1);
    for (int i = 0; i < N_ALPHA; i++) {
        const int row = i < 20 ? 0 : 1, col = i < 20 ? i : i - 20;
        const int x = 2 + col * 6, y = 39 + row * 7;
        const char c[2] = { alpha[i] == ' ' ? '_' : alpha[i], 0 };
        if (i == cur) { vs_fill(s, x - 1, y - 1, 5, 7, 1); vs_text(s, x, y, c, 1, 0); }
        else vs_text(s, x, y, c, 1, 1);
    }
}

static void vs_page_sound(VoiceScreen* s, const Voice* v)
{
    const VsRow* rows[VS_ROWS2_MAX];
    const int n = vs_rows2(v, rows);
    char buf[24], lab[12];
    int cur = s->row2, first;
    if (cur >= n) cur = n - 1;
    if (cur < 0) cur = 0;
    /* the five blocks, the current one framed; the favourite in force at right */
    for (int i = 0; i < VB_N; i++) {
        const int x = 2 + i * 18;
        vs_bmp(s, x + 3, 2, vs_strip_bmp[i], 1);
        if (vs_lockopt(v) && vs_block_locked(v, i)) { vs_fill(s, x + 11, 8, 6, 9, 0); vs_padlock(s, x + 12, 9, 1); }
        if (i == VB_IN && !v->gate_is_open) { vs_fill(s, x + 12, 1, 5, 5, 0); vs_disc(s, x + 14, 3, 1, 1); }  /* gate shut */
        if (i == rows[cur]->block) vs_rrect(s, x, 0, 18, 16, 1, 2);
    }
    vs_fill(s, 96, 1, 31, 14, 1);
    if (v->program >= N_PROGRAM) { buf[0] = 'U'; buf[1] = (char)('1' + v->program - N_PROGRAM); buf[2] = 0; }
    else copy_bounded(buf, sizeof(buf), "PROG");
    vs_ctext(s, 111, 5, buf, 1, 0);
    vs_hl(s, 0, 17, VS_W, 1);

    if (s->save_mode) {
        vs_text(s, 2, 20, "SAVE TO", 1, 1);
        vs_rtext(s, 126, 20, "USER = OK", 1, 1);
        for (int u = 0; u < N_USER; u++) {
            const int x = (u % 2) * 64, y = 28 + (u / 2) * 8, on = (u == s->save_pick);
            char t[16];
            t[0] = 'U'; t[1] = (char)('1' + u); t[2] = ' '; t[3] = 0;
            if (v->user[u].filled) vs_cat(t, (v->user[u].name[0] && !name_blank(v->user[u].name)) ? v->user[u].name : "(SON)", sizeof(t));
            else vs_cat(t, "--", sizeof(t));
            if (on) vs_fill(s, x, y - 1, 63, 8, 1);
            vs_text(s, x + 2, y, t, 1, !on);
        }
        vs_footer(s, "OK", "CANCEL", v->next_prev, v->browse_was);
        return;
    }
    if (v->page_mode == 1) {
        char pad[NAME_LEN + 1];
        const int u = (v->program >= N_PROGRAM) ? v->program - N_PROGRAM
                    : (int)(ctl_read(v, CTL_USER_SLOT) + 0.5f) - 1;
        name_pad(pad, v->page_buf);
        copy_bounded(buf, sizeof(buf), "NAME U");
        buf[6] = (char)('1' + (u < 0 ? 0 : (u >= N_USER ? N_USER - 1 : u))); buf[7] = 0;
        vs_text(s, 2, 20, buf, 1, 1);
        vs_rtext(s, 126, 20, "USER = OK", 1, 1);
        for (int i = 0; i < NAME_LEN; i++) {
            const int x = 6 + i * 9;
            const char c[2] = { pad[i], 0 };
            vs_text(s, x, 28, c, 2, 1);
            if (i == v->page_pos && ((s->tick >> 2) & 1)) vs_hl(s, x, 38, 7, 1);
        }
        vs_text(s, 70, 28, "ENC1 POS", 1, 1);
        vs_text(s, 70, 34, "ENC2 LETR", 1, 1);
        for (int i = -4; i <= 4; i++) {
            const int k = (v->page_letter + i + N_ALPHA * 2) % N_ALPHA, x = 72 + (i + 4) * 6;
            const char c[2] = { alpha[k] == ' ' ? '_' : alpha[k], 0 };
            if (i == 0) { vs_fill(s, x - 1, 41, 5, 7, 1); vs_text(s, x, 42, c, 1, 0); }
            else vs_text(s, x, 42, c, 1, 1);
        }
        vs_footer(s, "OK", "CANCEL", v->next_prev, v->browse_was);
        return;
    }
    if (s->list_t > 0.0) {
        /* the program list, by family, while encoder 2 turns on PROGRAM */
        for (int i = -1; i <= 1; i++) {
            const int idx = v->program + i, y = 20 + (i + 1) * 8;
            if (idx < 0 || idx >= N_PROGRAM + N_USER) continue;
            if (i == 0) vs_fill(s, 0, y - 1, VS_W, 8, 1);
            vs_text(s, 2, y, vs_family(idx), 1, i != 0);
            vs_text(s, 30, y, program_label(v, idx, lab, sizeof(lab)), 1, i != 0);
        }
    } else {
        first = cur - 1;
        if (first > n - 3) first = n - 3;
        if (first < 0) first = 0;
        for (int i = 0; i < 3; i++) {
            const int k = first + i, y = 19 + i * 8;
            const VsRow* r;
            int on;
            if (k >= n) break;
            r = rows[k]; on = (k == cur);
            if (on) vs_fill(s, 0, y - 1, VS_W, 8, 1);
            switch (r->kind) {
            case 0:
                vs_text(s, 2, y, "PROGRAM", 1, !on);
                vs_rtext(s, 126, y, program_label(v, v->program, lab, sizeof(lab)), 1, !on);
                break;
            case 1: {
                const int u = (v->program >= N_PROGRAM) ? v->program - N_PROGRAM : -1;
                vs_text(s, 2, y, "NAME", 1, !on);
                if (u >= 0) {
                    copy_bounded(buf, sizeof(buf), (v->user[u].name[0] && !name_blank(v->user[u].name)) ? v->user[u].name : "--");
                } else copy_bounded(buf, sizeof(buf), "TURN = EDIT");
                vs_rtext(s, 126, y, buf, 1, !on);
                break;
            }
            case 2:
                vs_cut(buf, r->label, 8, sizeof(buf));
                vs_text(s, 2, y, buf, 1, !on);
                if (r->arg == CTL_GATE) {
                    /* GATE: the bar is the threshold; the tick is the voice
                       (or the hiss) now, on the same dB scale - set the
                       threshold just right of where the tick sits in silence */
                    const float lo = ctl_spec[CTL_GATE].min, hi = ctl_spec[CTL_GATE].max;
                    const float g = param_read(v, CTL_GATE);
                    const int off = g <= lo + 0.5f;
                    float lvl = lin_to_db(v->gate_meter > 1e-5f ? v->gate_meter : 1e-5f);
                    int tx;
                    if (lvl < lo) lvl = lo;
                    if (lvl > hi) lvl = hi;
                    tx = 39 + vs_round(29.0f * (lvl - lo) / (hi - lo));
                    vs_rect(s, 38, y, 32, 5, !on);
                    if (!off) vs_fill(s, 39, y + 1, vs_round(30.0f * vs_frac(v, CTL_GATE)), 3, !on);
                    vs_vl(s, tx - 1, y - 1, 7, on); vs_vl(s, tx, y - 1, 7, !on); vs_vl(s, tx + 1, y - 1, 7, on);
                    if (off) copy_bounded(buf, sizeof(buf), "OFF");
                    else {
                        vs_value_text(v, CTL_GATE, buf, sizeof(buf));
                        vs_cat(buf, v->gate_is_open ? " OPEN" : " SHUT", sizeof(buf));
                    }
                    vs_rtext(s, 126, y, buf, 1, !on);
                    break;
                }
                vs_rect(s, 38, y, 50, 5, !on);
                vs_fill(s, 39, y + 1, vs_round(48.0f * vs_frac(v, r->arg)), 3, !on);
                vs_value_text(v, r->arg, buf, sizeof(buf));
                vs_rtext(s, 126, y, buf, 1, !on);
                break;
            default:
                vs_padlock(s, 2, y - 1, !on);
                vs_text(s, 9, y, r->label + 5, 1, !on);   /* "LOCK GATE" -> GATE */
                vs_rtext(s, 126, y, lock_on(v, r->arg) ? "MINE" : "PROGRAM", 1, !on);
                break;
            }
        }
    }
    /* VOLUME: encoder 3, always */
    vs_text(s, 2, 45, "VOLUME", 1, 1);
    vs_rect(s, 30, 44, 58, 7, 1);
    vs_fill(s, 31, 45, vs_round(56.0f * vs_frac(v, CTL_OUTPUT)), 5, 1);
    vs_value_text(v, CTL_OUTPUT, buf, sizeof(buf));
    vs_rtext(s, 126, 45, buf, 1, 1);
    if (v->browse_slot >= 1) {
        char t[10] = "> ";
        const char* nm = program_label(v, N_PROGRAM + v->browse_slot - 1, lab, sizeof(lab));
        vs_cat(t, nm, 8);
        vs_footer(s, (v->next_prev && v->next_done) ? "SAVE" : "USER", t, v->next_prev || v->program >= N_PROGRAM, 1);
    } else {
        vs_footer(s, (v->next_prev && v->next_done) ? "SAVE" : "USER", "BROWSE",
                  v->next_prev || v->program >= N_PROGRAM, v->browse_was);
    }
}

/* ------------------------------------------------------------ input ----- */

/* the setting back to what the program says */
static void vs_reset_ctl(Voice* self, int i)
{
    const float* row;
    float val;
    int u;
    if (i < 0 || i >= (int)CTL_COUNT || program_col[i] < 0 || self->program <= 0) return;
    u = self->program - N_PROGRAM;
    row = (u >= 0) ? ((u < N_USER && self->user[u].filled) ? self->user[u].value : NULL)
                   : program_value[self->program];
    if (!row) return;
    val = row[program_col[i]];
    if (!(val >= ctl_spec[i].min)) val = ctl_spec[i].min;
    if (val > ctl_spec[i].max)     val = ctl_spec[i].max;
    self->ctl_mine[i] = 0u;
    self->ctl_seen[i] = val;
    push_port(self, i, val);
    vs_msg(&self->scr, vs_param_name(i), "PROGRAM");
}

static void vs_turn_ctl(Voice* self, int i, int d, int enc)
{
    float val = param_read(self, i) + (float)flicked(self, enc, d) * vs_step(i);
    if (val < ctl_spec[i].min) val = ctl_spec[i].min;
    if (val > ctl_spec[i].max) val = ctl_spec[i].max;
    self->ctl_seen[i] = val;
    self->ctl_mine[i] = 1u;
    push_port(self, i, val);
}

static void vs_editor_open(Voice* self)
{
    int u = (self->program >= N_PROGRAM) ? self->program - N_PROGRAM : -1;
    if (u < 0) {
        u = (int)(ctl_read(self, CTL_USER_SLOT) + 0.5f) - 1;
        if (u < 0) u = 0;
        if (u >= N_USER) u = N_USER - 1;
    }
    name_set(self->page_buf, self->user[u].name);
    name_set(self->page_was, self->page_buf);
    self->page_mode = 1;
    self->page_pos = 0;
    self->page_letter = 0;
    self->page_idle = 0u;
    for (int k = 0; k < N_ALPHA; ++k) if (alpha[k] == self->page_buf[0]) { self->page_letter = k; break; }
}

/* the name: kept (ok) or put back */
static void vs_editor_close(Voice* self, int ok)
{
    int u = (self->program >= N_PROGRAM) ? self->program - N_PROGRAM : -1;
    self->page_mode = 0;
    if (!ok) { name_set(self->page_buf, self->page_was); popup(self, "NAME", "CANCELLED"); return; }
    if (u < 0) {
        u = (int)(ctl_read(self, CTL_USER_SLOT) + 0.5f) - 1;
        if (u < 0) u = 0;
        if (u >= N_USER) u = N_USER - 1;
        if (!self->user[u].filled) { self->scr.save_slot = u; self->scr.save_req = 1; }
    }
    name_set(self->user[u].name, self->page_buf);
    name_dirty(self);
    if (self->sched && self->sched->schedule_work) {
        const uint32_t tag = 1u;
        self->sched->schedule_work(self->sched->handle, sizeof(tag), &tag);
    }
    {
        char t[8] = "NAME U";
        t[6] = (char)('1' + u); t[7] = 0;
        popup(self, t, self->page_buf);
    }
}

/* page 2's three encoders (BUILD8): 1 walks the lines, 2 turns the line,
   3 is the output VOLUME. In the editor: 1 position, 2 letter, 3 yes/no. */
static void vs_page2_input(Voice* self, int d1, int d2, int d3)
{
    VoiceScreen* s = &self->scr;
    if (self->page_mode == 1) {
        if (d1) {
            int p = self->page_pos + (d1 > 0 ? 1 : -1);
            if (p < 0) p = 0;
            if (p >= NAME_LEN) p = NAME_LEN - 1;
            self->page_pos = p;
            self->page_letter = 0;
            for (int k = 0; k < N_ALPHA; ++k) if (alpha[k] == self->page_buf[p]) { self->page_letter = k; break; }
        }
        if (d2) {
            char tmp[NAME_LEN + 1];
            int l = (self->page_letter + flicked(self, 1, d2)) % N_ALPHA;
            while (l < 0) l += N_ALPHA;
            self->page_letter = l;
            for (int k = 0; k < NAME_LEN; ++k) tmp[k] = self->page_buf[k] ? self->page_buf[k] : ' ';
            tmp[NAME_LEN] = '\0';
            tmp[self->page_pos] = alpha[l];
            name_set(self->page_buf, tmp);
        }
        if (d3) { vs_editor_close(self, d3 > 0); push_port(self, CTL_ENC_VALUE, 0.5f); self->enc_have[2] = 0u; }
        return;
    }
    {
        const VsRow* rows[VS_ROWS2_MAX];
        const int n = vs_rows2(self, rows);
        if (s->row2 >= n) s->row2 = n - 1;
        if (d1) {
            int r = s->row2 + (d1 > 0 ? 1 : -1);
            self->enc_when[0] = self->blocks;
            if (r < 0) r = 0;
            if (r >= n) r = n - 1;
            s->row2 = r;
            s->list_t = 0.0;
        }
        if (d2) {
            const VsRow* r = rows[s->row2];
            switch (r->kind) {
            case 0: {
                int pr = self->program + flicked(self, 1, d2);
                if (pr < 0) pr = 0;
                if (pr >= N_PROGRAM + N_USER) pr = N_PROGRAM + N_USER - 1;
                if (pr != self->program) program_enter(self, pr);
                s->list_t = VS_LIST_S;
                break;
            }
            case 1: vs_editor_open(self); break;
            case 2: vs_turn_ctl(self, r->arg, d2, 1); break;
            default: push_port(self, CTL_LOCK_GATE + r->arg, d2 > 0 ? 1.0f : 0.0f); break;
            }
        }
        if (d3) vs_turn_ctl(self, CTL_OUTPUT, d3, 2);
    }
}

/* the click of encoder 2, on either page: the pointed setting back to the program */
static void vs_click_reset(Voice* self, int page)
{
    if (page == 0) {
        const int fx = self->fx_point, k = vs_sel_of(&self->scr, fx);
        if (k < vs_nrows(fx)) vs_reset_ctl(self, vs_rows[fx][k]);
    } else {
        const VsRow* rows[VS_ROWS2_MAX];
        const int n = vs_rows2(self, rows);
        if (self->scr.row2 < n && rows[self->scr.row2]->kind == 2) vs_reset_ctl(self, rows[self->scr.row2]->arg);
    }
}

/* ------------------------------------------------------------ render ---- */

static void vs_banner(VoiceScreen* s)
{
    int w = vs_tw(s->msg_title, 1) + 8, w2 = vs_tw(s->msg_body, 2) + 8, bw = w > w2 ? w : w2;
    int bx;
    if (bw < 50) bw = 50;
    if (bw > 124) bw = 124;
    bx = 64 - bw / 2;
    vs_fill(s, bx, 18, bw, 26, 0); vs_rrect(s, bx, 18, bw, 26, 1, 2);
    vs_ctext(s, 64, 21, s->msg_title, 1, 1);
    vs_ctext(s, 64, 29, s->msg_body, 2, 1);
}

static void vs_render(VoiceScreen* s, const Voice* v, int p)
{
    VsPage* pg = &s->page[p];
    memset(pg->cur, 0, VS_BYTES);
    s->fb = pg->cur;
    s->ox = 0; s->oy = 0; s->cx0 = 0; s->cy0 = 0; s->cx1 = VS_W; s->cy1 = VS_H;
    if (p == VS_PAGE_FX) vs_page_fx(s, v); else vs_page_sound(s, v);
    if (s->msg_t > 0.0) vs_banner(s);
}

/* ------------------------------------------------------------ sending --- */

static void vs_flush(VoiceScreen* s, VsPage* pg, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)pg->h + 7) / 8;
    uint8_t buf[8 * VS_STRIDE];
    if (nb > VS_H / 8) nb = VS_H / 8;
    for (int i = 0; i < nb; i++) {
        int band = (pg->band0 + i) % nb;
        int y0 = band * 8, y1 = y0 + 8, c0 = VS_STRIDE, c1 = -1;
        int bw = ((int)pg->w + 7) / 8, stride, cost, width;
        if (y1 > (int)pg->h) y1 = (int)pg->h;
        if (bw > VS_STRIDE) bw = VS_STRIDE;
        if (mandatory) { c0 = 0; c1 = bw - 1; }
        else for (int y = y0; y < y1; y++)
            for (int c = 0; c < bw; c++)
                if (pg->cur[y * VS_STRIDE + c] != pg->dev[y * VS_STRIDE + c]) {
                    if (c < c0) c0 = c;
                    if (c > c1) c1 = c;
                }
        if (c1 < 0) continue;
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (double)cost > pg->tokens) {
            pg->band0 = band;
            pg->skipped++;
            return;
        }
        pg->tokens -= (double)cost;
        if (pg->tokens < 0.0) pg->tokens = 0.0;
        for (int y = y0; y < y1; y++)
            memcpy(buf + (y - y0) * stride, pg->cur + y * VS_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)pg->w) width = (int)pg->w - c0 * 8;
        s->draw->draw_bitmap(s->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0,
                             (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (int y = y0; y < y1; y++)
            memcpy(pg->dev + y * VS_STRIDE + c0, pg->cur + y * VS_STRIDE + c0, (size_t)stride);
        pg->sends++;
        pg->bytes += (uint32_t)cost;
    }
    pg->band0 = 0;
}

static void vs_msg(VoiceScreen* s, const char* title, const char* body)
{
    vs_cut(s->msg_title, title, 11, sizeof(s->msg_title));
    vs_cut(s->msg_body, body, 15, sizeof(s->msg_body));
    s->msg_t = VS_MSG_S;
}

/* the clocks, and what the screen notices by itself (the effect changed:
   a slide; the program changed by encoder 1: the list) */
static void vs_watch(VoiceScreen* s, const Voice* v, double dt)
{
    s->clock += dt;
    s->anim += dt;
    while (s->anim >= VS_ANIM_S) { s->anim -= VS_ANIM_S; s->tick++; }
    if (s->msg_t > 0.0)   { s->msg_t -= dt;   if (s->msg_t < 0.0)   s->msg_t = 0.0; }
    if (s->list_t > 0.0)  { s->list_t -= dt;  if (s->list_t < 0.0)  s->list_t = 0.0; }
    if (s->slide_t > 0.0) { s->slide_t -= dt; if (s->slide_t < 0.0) s->slide_t = 0.0; }
    if (v->fx_point != s->fx_seen) {
        const int from = s->fx_seen;
        s->slide_from = from;
        s->slide_dir = ((from + 1) % (int)FX_N == v->fx_point) ? 1 : -1;
        s->slide_t = VS_SLIDE_S;
        s->fx_seen = v->fx_point;
    }
    if (v->page_mode == 1) s->list_t = 0.0;
}

static int vs_moving(const VoiceScreen* s)
{
    return s->slide_t > 0.0;
}

/* From run(), every block, for each page. A new handle = a new showing:
   everything must be drawn again, and it is HERE that we learn it, so that
   the picture and its copy are only ever touched by run(). */
static void vs_tick(VoiceScreen* s, const Voice* v, double dt)
{
    int any = 0;
    if (!s->draw) return;
    vs_watch(s, v, dt);
    for (int p = 0; p < VS_PAGES; p++) {
        VsPage* pg = &s->page[p];
        ALABS_HMI_Widget wh = __atomic_load_n(&pg->handle, __ATOMIC_ACQUIRE);
        if (!wh) { pg->last = NULL; continue; }
        any = 1;
        if (wh != pg->last) {
            pg->last = wh;
            pg->w = pg->pw; pg->h = pg->ph;
            memset(pg->dev, 0, VS_BYTES);
            pg->virgin = 1;
            pg->band0 = 0;
        }
        pg->move_since += dt;
        pg->tokens += dt * VS_RATE_BPS;
        if (pg->tokens > VS_BUCKET) pg->tokens = VS_BUCKET;
        pg->since += dt;
        if (pg->since < VS_PERIOD_S && !pg->virgin) continue;
        if (p == VS_PAGE_FX && vs_moving(s) && !pg->virgin && pg->move_since < VS_MOVE_S) {
            vs_flush(s, pg, wh, 0); pg->since = 0.0; continue;
        }
        pg->move_since = 0.0;
        pg->since = 0.0;
        vs_render(s, v, p);
        pg->frames++;
        vs_flush(s, pg, wh, pg->virgin);
        pg->virgin = 0;
    }
    (void)any;
}

#endif /* VOICE_SCREEN_H */

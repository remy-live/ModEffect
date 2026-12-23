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
static void ms_invert(MfxScreen* s, int x, int y, int w, int h)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int X = x + i + s->ox, Y = y + j + s->oy;
        if (X >= s->cx0 && X < s->cx1 && Y >= s->cy0 && Y < s->cy1)
            s->fb[Y * MS_STRIDE + (X >> 3)] ^= (uint8_t)(0x80u >> (X & 7));
    }
}

/* ------------------------------------------------------------ text ------ */

static int ms_len(const char* t) { int n = 0; while (t && t[n] && n < 40) n++; return n; }
/* append, never past the buffer */
static void ms_cat(char* d, const char* a, int cap)
{
    int n = ms_len(d);
    for (int i = 0; a && a[i] && n < cap - 1; i++) d[n++] = a[i];
    d[n] = 0;
}

/* ------------------------------------------------------------ knobs ----- */

enum { LOOK_SKIRT = 0, LOOK_CHROME, LOOK_DARK };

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

typedef struct { int kx[3], ky, kr, ly, vy, ph; } AmpLayout;
typedef struct { float v[3]; char lab[3][9]; char val[3][9]; } Knobs3;

/* ------------------------------------------------------------ effects --- */

enum { IC_DRIVE = 0, IC_FUZZ, IC_CHORUS, IC_DELAY, IC_SOLO, IC_COMP, IC_TREM, IC_OCT, IC_REV, IC_AMP, IC_TUNER };

/* ------------------------------------------------------------ state ----- */

static const char* ms_slot_short(const Mfx* m, int sl)
{
    return sl == SLOT_AMP ? amp_foot_name(m->amp_cur) : slot_name(sl);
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

#include "mfx-stage.h"                    /* the layout of the board (BUILD58) */

/* The tuner's page: its body is TUNER ECRAN's (tuner_screen.c: the note big, a
   needle with mass on -50..+50, the box that fills when in tune), between our
   two bands. Encoder cells: the mode, whether the sound passes, the input. */
static void ms_body_tuner(MfxScreen* s, const Mfx* m)
{
    TunerView v;
    double dt = s->clock - s->tsc_clock;
    const int running = m->tuner_on && m->tuner;
    memset(&v, 0, sizeof v);
    if (running) tuner_view(m->tuner, &v);
    else { v.mode_auto = 1; v.flash = "SW 2 = START"; }
    v.hint = 0;                  /* a switch held is not announced here: the word comes at the release */
    if (dt < 0.0 || dt > 0.5) dt = 0.04;
    s->tsc_clock = s->clock;
    tsc_render(&s->tsc, &v, dt);
    for (int y = TSC_BODY_Y0 - 1; y <= TSC_BODY_Y1 + 1; y++)
        for (int x = 0; x < MS_W; x++)
            ms_px(s, x, y, (s->tsc.cur[y * TSC_STRIDE + (x >> 3)] >> (7 - (x & 7))) & 1);

    const int muted = m->tuner && tuner_is_muted(m->tuner);
    const int source = m->tuner ? tuner_source(m->tuner) : 0;
    char mode[12];
    if (v.mode_auto) snprintf(mode, sizeof mode, "AUTO");
    else snprintf(mode, sizeof mode, "STRING %c", "EADGBE"[v.target >= 0 && v.target < 6 ? v.target : 0]);
    const char* const name[3] = { mode, muted ? "MUTE" : "SOUND", source == 0 ? "IN 1" : source == 1 ? "IN 2" : "IN 1+2" };
    const int lit[3] = { 0, muted, 0 };
    sg_top(s, name, lit);
    sg_bottom(s, "NAV EXIT", running ? (muted ? "MUTED" : "LIVE") : "START", 0, muted);
}

/* ------------------------------------------------------------ banners --- */

/* a framed word over the body: a title in figures' letters, a line under it,
   and, while something is held, how far the hold has come */
static void ms_banner(MfxScreen* s, const char* title, const char* body, const char* sub, float bar)
{
    (void)sub;
    const int wt = sg_width(&ST_FB, title), wb = sg_width(&ST_F5, body);
    const int w = (wt > wb ? wt : wb) + 12, x = 64 - (w + 1) / 2;
    ms_fill(s, x - 1, 15, w + 2, 32, 0);
    ms_rect(s, x, 16, w, 30, 1);
    ms_rect(s, x + 2, 18, w - 4, 26, 1);
    sg_text_c(s, &ST_FB, 64, 20, title, 1);
    sg_text_c(s, &ST_F5, 64, 34, body, 1);
    if (bar >= 0.0f) {
        ms_rect(s, 30, 46, 68, 5, 1);
        ms_fill(s, 31, 47, (int)((bar > 1.0f ? 1.0f : bar) * 66.0f), 3, 1);
    }
}

static void ms_overlays(MfxScreen* s, const Mfx* m)
{
    /* the looper holds the effects that follow it: say so in a corner */
    if (m->hold_what != HOLD_NONE && m->hold_what < 8 && m->pair_state == PAIR_OFF) {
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

/* ------------------------------------------------------------ moving --- */

static int ms_nav_style(const Mfx* m)
{
    int v = (int)(*m->port[P_SCREEN_NAV] + 0.5f);
    return v < NAV_ZOOM || v > NAV_DIRECT ? NAV_ZOOM : v;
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

    if (m->scn_open) {
        if (m->scn_edit) sg_scene_name(s, m); else sg_scenes(s, m);
        ms_overlays(s, m);
        return;
    }
    if (m->pair_state != PAIR_OFF) {
        sg_pair(s, m);
        ms_overlays(s, m);
        return;
    } else if (m->sel != SLOT_TUNER) {
        if (m->back && extra_count(m) > 0) sg_back(s, m);
        else sg_effect(s, m, m->sel);
        ms_overlays(s, m);
        sg_feet(s, m);
        return;
    } else if (m->back && !m->tuner_on) {            /* behind the tuner: the board */
        sg_board(s, m);
        ms_overlays(s, m);
        sg_feet(s, m);
        return;
    } else {
        ms_body_tuner(s, m);
        ms_overlays(s, m);
        return;
    }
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

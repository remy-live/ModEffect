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

/* ------------------------------------------------------------ text ------ */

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

#define MS_CHAIN_LINES 3
static int ms_line_on(const Mfx* m, int sl, int line)
{
    return chain_line_on(m, sl, line);
}
static int ms_follows(const Mfx* m, int sl)
{
    return sl >= 0 && sl <= N_FX + 1 && ms_line_on(m, sl, 2) && MS_CHAIN_LINES;
}

#include "mfx-stage.h"                    /* the layout of the board (BUILD58) */

/* The tuner's page: its body is TUNER ECRAN's (tuner_screen.c: the note big, a
   needle with mass on -50..+50, the box that fills when in tune), between our
   two bands. Encoder cells: the mode, whether the sound passes, the input. */
/* The tuner: its body is TUNER ECRAN's drawing (tuner_screen.c), between the
   two bands of this pedal; its notice comes last, over the switch words. */
static void ms_tuner_page(MfxScreen* s, const Mfx* m)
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

    const int muted = m->tuner && tuner_is_muted(m->tuner);
    const int source = m->tuner ? tuner_source(m->tuner) : 0;
    char mode[12];
    if (v.mode_auto) snprintf(mode, sizeof mode, "AUTO");
    else snprintf(mode, sizeof mode, "STRING %c", "EADGBE"[v.target >= 0 && v.target < 6 ? v.target : 0]);
    const char* const name[3] = { mode, muted ? "MUTE" : "SOUND", source == 0 ? "IN 1" : source == 1 ? "IN 2" : "IN 1+2" };
    const int lit[3] = { 0, muted, 0 };
    sg_top(s, name, lit);
    tsc_body(&s->tsc, &s->cv, &v, dt);
    sg_bottom(s, "NAV EXIT", running ? (muted ? "MUTED" : "LIVE") : "START", 0, muted);
    tsc_notice(&s->cv, &v);
}
static void ms_banner(MfxScreen* s, const char* title, const char* body, const char* sub, float bar)
{
    (void)sub;
    const int wt = ru_width(RU_FB, title), wb = ru_width(RU_F5, body);
    const int w = (wt > wb ? wt : wb) + 12, x = 64 - (w + 1) / 2;
    ru_rect(&s->cv, x - 1, 15, w + 2, 32, 0);
    ru_frame(&s->cv, x, 16, w, 30, 1);
    ru_frame(&s->cv, x + 2, 18, w - 4, 26, 1);
    ru_text_c(&s->cv, RU_FB, 64, 20, title, 1);
    ru_text_c(&s->cv, RU_F5, 64, 34, body, 1);
    if (bar >= 0.0f) {
        sg_bar(s, 30, 46, 68, 5, bar);        /* the board's own gauge: never empty */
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
}

/* ------------------------------------------------------------ footer ---- */

/* ------------------------------------------------------------ moving --- */

static void ms_page(MfxScreen* s, const Mfx* m);

/* the page's name, over everything: a lit tab hanging from the top */
static void ms_name_tag(MfxScreen* s)
{
    const int w = ru_width(RU_F57, s->name) + 10, x = 64 - (w + 1) / 2;
    ru_rect(&s->cv, x - 1, 0, w + 2, 12, RU_DARK);
    ru_rect(&s->cv, x, 0, w, 10, RU_LIT);
    ru_rect(&s->cv, x + 1, 10, w - 2, 1, RU_LIT);
    ru_text_c(&s->cv, RU_F57, 64, 2, s->name, RU_DARK);
}


static void ms_render(MfxScreen* s, const Mfx* m)
{
    ru_begin(&s->cv, s->cur, s->list + 4);
    ms_page(s, m);
    if (s->name_t > 0.0 && s->name[0]) ms_name_tag(s);
    if (ru_seal(&s->cv, s->list)) memcpy(s->web, s->list, sizeof s->web);   /* a whole list: the page may have it */
}

/* which page, and what lies over it */
static void ms_page(MfxScreen* s, const Mfx* m)
{
    if (m->scn_open) {
        if (m->scn_edit) sg_scene_name(s, m); else sg_scenes(s, m);
        ms_overlays(s, m);
        return;
    }
    if (s->second) {
        /* the second screen: the fine settings of the effect in hand; behind
           the tuner, the board */
        if (m->sel == SLOT_TUNER || extra_count(m) <= 0) sg_board(s, m);
        else if (extra_count(m) <= 3) sg_fine_direct(s, m);
        else sg_back(s, m);
        sg_feet(s, m);
        ms_overlays(s, m);
        return;
    }
    if (m->pair_state != PAIR_OFF) {
        sg_pair(s, m);
        ms_overlays(s, m);
        return;
    } else if (m->sel != SLOT_TUNER) {
        /* the pedal turns round in MS_BACK_MOVE: the side drawn is the one more than half in view */
        if (s->pg >= 0.5f && extra_count(m) > 0) {
            /* the back that came up under the second page's encoders shows what
               they hold: one setting each when there are three or fewer */
            if (m->back_enc && extra_count(m) <= 3) sg_fine_direct(s, m);
            else sg_back(s, m);
        }
        else sg_effect(s, m, m->sel);
        sg_feet(s, m);
        ms_overlays(s, m);
        return;
    } else if (s->pg >= 0.5f && !m->tuner_on) {      /* behind the tuner: the board */
        sg_board(s, m);
        sg_feet(s, m);
        ms_overlays(s, m);
        return;
    } else {
        ms_tuner_page(s, m);
        ms_overlays(s, m);
        return;
    }
}

/* ------------------------------------------------------------ sending --- */

/* the byte columns of one 8-line band that differ from what the device has */
static int ms_band_span(const MfxScreen* s, int band, int* c0, int* c1, int* y1)
{
    const int y0 = band * 8;
    int bw = ((int)s->w + 7) / 8;
    *y1 = y0 + 8; *c0 = MS_STRIDE; *c1 = -1;
    if (*y1 > (int)s->h) *y1 = (int)s->h;
    if (bw > MS_STRIDE) bw = MS_STRIDE;
    for (int y = y0; y < *y1; y++)
        for (int c = 0; c < bw; c++)
            if (s->cur[y * MS_STRIDE + c] != s->dev[y * MS_STRIDE + c]) {
                if (c < *c0) *c0 = c;
                if (c > *c1) *c1 = c;
            }
    return *c1 >= 0;
}

/* the changed 8-line bands, narrowed to byte columns, paid with tokens. A
   picture leaves whole or waits: everything that changed is priced first,
   and if it cannot be paid nothing is sent - unless it is more than the
   bucket will ever hold; then it leaves band by band, and the unpaid band
   is where the next pass starts, so none is starved. */
static void ms_flush(MfxScreen* s, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)s->h + 7) / 8;
    uint8_t buf[8 * MS_STRIDE];
    if (nb > MS_H / 8) nb = MS_H / 8;
    if (!mandatory) {
        double total = 0.0;
        for (int band = 0; band < nb; band++) {
            int c0, c1, y1;
            if (ms_band_span(s, band, &c0, &c1, &y1)) total += (double)((c1 - c0 + 1) * (y1 - band * 8));
        }
        if (s->tokens < total && total <= MS_BUCKET) { s->skipped++; return; }
    }
    for (int i = 0; i < nb; i++) {
        int band = (s->band0 + i) % nb;
        int y0 = band * 8, y1, c0, c1;
        int bw = ((int)s->w + 7) / 8, stride, cost, width;
        if (bw > MS_STRIDE) bw = MS_STRIDE;
        if (!ms_band_span(s, band, &c0, &c1, &y1) && !mandatory) continue;
        if (mandatory) { c0 = 0; c1 = bw - 1; }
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
/* The page's name ("RHYTHM", "FINE SET"...), written on the web page of the
   pedal, one character a port. Shown for a moment on top of the screen when
   the page appears (port pn_show) and whenever the name changes. */
#define MS_NAME_S   1.0
#define MS_NAME_N   16

static void ms_name_read(const Mfx* m, int second, char out[MS_NAME_N + 1])
{
    const uint32_t first = second ? P_PN2_0 : P_PN1_0;
    int n = 0;
    for (; n < MS_NAME_N; ++n) {
        const int c = (int)(*m->port[first + (uint32_t)n] + 0.5f);
        if (c < 32 || c > 126) break;
        out[n] = (char)c;
    }
    while (n > 0 && out[n - 1] == ' ') --n;
    out[n] = 0;
}

/* ---- the cadence of the pictures ----
   Carried over from the B57 as the B77 still has it: the state of the old
   animated screen (zoom between effects, amp slide, back of the pedal). Nothing
   of it is drawn any more, but it still decides WHEN a picture is drawn after
   the cursor moves (fewer pictures while "it moves"), and the web page's list
   follows that pace. Kept for identity with the B77; a candidate for removal
   once Rémy agrees the pace may change. */
static int ms_nav_style(const Mfx* m)
{
    int v = (int)(*m->port[P_SCREEN_NAV] + 0.5f);
    return v < NAV_ZOOM || v > NAV_DIRECT ? NAV_ZOOM : v;
}
static int ms_page2_ok(const Mfx* m)
{
    /* the tuner slot has a back too: which effect is in the cycle */
    return m->pair_state == PAIR_OFF && !m->tuner_on && (m->sel == SLOT_TUNER || extra_count(m) > 0);
}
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
    /* the back follows the plugin's own state (switch 1 held) */
    s->pg_hold = (m->back && ms_page2_ok(m)) ? 1.0 : 0.0;
    s->p2_t = 0.0;
    if (0)
    if (s->p2_t >= MS_PAGE2_S - 1e-6 && ms_page2_ok(m)) { s->p2_t = 0.0; s->pg_hold = MS_BACK_S; }
    {   /* a hand on encoders 1-3 wants the front: page 2 goes down */
        static const uint32_t FP[3] = { P_ENC1, P_ENC2, P_ENC3 };
        for (int e = 0; e < 3; e++) {
            const float v = *m->port[FP[e]];
            s->p1_last[e] = v;
        }
    }
    if (s->pg_hold > 0.0) { s->pg += (float)(dt / MS_BACK_MOVE); if (s->pg > 1.0f) s->pg = 1.0f; }
    else { s->pg -= (float)(dt / MS_BACK_MOVE); if (s->pg < 0.0f) s->pg = 0.0f; }

    /* the cursor moved: zoom out and glide, or scroll, or nothing */
    if (fresh) { s->nav_seen = m->sel; s->zoom = 1.0f; s->zoom_to = 1; s->cam = (float)m->sel; s->scr_t = 0.0; s->pg = 0.0f; s->pg_hold = 0.0; }
    if (m->sel != s->nav_seen) {
        const int from = s->nav_seen, style = ms_nav_style(m);
        s->nav_seen = m->sel;
        s->pg = 0.0f;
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

    /* the page's name: when the page appears, and when the name changes */
    {
        char name[MS_NAME_N + 1];
        if (s->name_t > 0.0) { s->name_t -= dt; if (s->name_t < 0.0) s->name_t = 0.0; }
        ms_name_read(m, s->second, name);
        if (strcmp(name, s->name)) {
            memcpy(s->name, name, sizeof s->name);
            s->name_t = MS_NAME_S;
        }
        /* a page that appears: one picture more (measured on the B77, not read in it) */
        if (fresh) s->name_t = MS_NAME_S + MS_PERIOD_S;
        /* and never when the names are not asked for: turned off, a tab that is up goes at once */
        if (!(*m->port[P_PN_SHOW] > 0.5f)) s->name_t = 0.0;
    }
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

/* VOICE SCREEN -- the two drawn pages of Voice, 128 x 64, one bit a pixel.

   Both pages are laid out like every other page of the board (stage-kit.h):
   what the three encoders turn across the top, what the two switches do
   across the bottom, and between them a list of lines - three that scroll
   and a fourth that stays.

     page 1 EFFECTS  the settings of the effect NAV points at. Encoder 1
                     walks the lines, encoder 2 turns the one pointed at,
                     encoder 3 turns the last line: how much of the effect.
                     Switch 1 steps through the effects, switch 2 turns the
                     pointed one on and off.
     page 2 SOUNDS   the strip that every sound goes through. Encoder 1
                     walks the lines, encoder 2 turns the one pointed at,
                     encoder 3 is the volume. Switch 1 walks the favourites,
                     switch 2 browses them.

   Everything comes from the same state as the firmware text (paint()), so
   the two cannot contradict each other. Included from voice.c before run().
   No libm, no allocation, bounded loops.

   Sending: the wanted picture is compared with the one the device already
   has; only the changed 8-line bands go, narrowed to byte columns, paid
   with tokens; the first frame of a showing goes whole. */

#ifndef VOICE_SCREEN_H
#define VOICE_SCREEN_H

#include "stage-kit.h"

static inline float vs_clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static int vs_len(const char* t) { int n = 0; while (t && t[n] && n < 40) n++; return n; }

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

/* ------------------------------------------------------------ tables ---- */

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

/* a line of page 2: kind 0 = PROGRAM, 1 = NAME, 2 = a control, 3 = a lock */
typedef struct { uint8_t kind; int16_t arg; const char* label; } VsRow;
static const VsRow vs_rows2_all[] = {
    { 0, 0, "PROGRAM" },
    { 1, 0, "NAME" },
    { 2, CTL_IN_GAIN, "IN GAIN" },
    { 2, CTL_LOW_CUT, "LOW CUT" },
    { 2, CTL_GATE, "GATE" },
    { 3, 0, "LOCK GATE" },
    { 2, CTL_COMP, "COMP" },
    { 2, CTL_COMP_LEVEL, "COMP LVL" },
    { 2, CTL_DE_ESS, "DE-ESS" },
    { 2, CTL_DE_ESS_FREQ, "SS FREQ" },
    { 3, 1, "LOCK COMP" },
    { 3, 2, "LOCK DE-ESS" },
    { 2, CTL_BODY, "BODY" },
    { 2, CTL_MID_FREQ, "MID HZ" },
    { 2, CTL_PRESENCE, "PRESENCE" },
    { 2, CTL_AIR, "AIR" },
    { 3, 3, "LOCK EQ" },
    { 2, CTL_DRIVE, "DRIVE" },
    { 2, CTL_FEEDBACK, "NO HOWL" },
    { 3, 4, "LOCK DRIVE" },
    { 3, 9, "LOCK HOWL" },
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

/* the families of the program list, by index of program_name */
static const char* vs_family(int prog)
{
    if (prog <= 0)  return "-";
    if (prog <= 7)  return "SOLO";
    if (prog <= 18) return "SING";
    if (prog <= 29) return "DOUBLE";
    if (prog <= 38) return "OTHER";
    if (prog <= 42) return "HARMO";
    if (prog <= 47) return "GRID";
    if (prog <= 60) return "ECHO";
    if (prog <= 72) return "INSTR";
    return "USER";
}

/* ------------------------------------------------------------ drawing --- */

#define VS_LINES   3            /* the lines that scroll; the fourth stays */
#define VS_LAST_Y  42           /* the line that stays, under its dotted rule */

/* a line with a gauge */
static void vs_gauge_line(VoiceScreen* s, const Voice* v, int y, const char* name, int ctl, int here)
{
    char value[20];
    vs_value_text(v, ctl, value, sizeof(value));
    sk_line(&s->cv, y, name, value, here);
    sk_bar(&s->cv, SK_BAR_X, y + 1, SK_BAR_W, 7, vs_frac(v, ctl));
}

/* the line that stays: what encoder 3 turns */
static void vs_last_line(VoiceScreen* s, const Voice* v, const char* name, int ctl)
{
    ru_dots(&s->cv, 0, 0, VS_LAST_Y - 1, RU_W);
    vs_gauge_line(s, v, VS_LAST_Y, name, ctl, 0);
}

/* which line is at the top when `sel` of `n` is pointed at */
static int vs_first_line(int sel, int n)
{
    int first = sel - 1;
    if (first > n - VS_LINES) first = n - VS_LINES;
    if (first < 0) first = 0;
    return first;
}

static void vs_row_head(char* out, size_t cap, int sel, int n)
{
    snprintf(out, cap, "ROW %d/%d", sel + 1, n);
}

/* ------------------------------------------------------------ page 1 ---- */

static void vs_tap_page(VoiceScreen* s, const Voice* v)
{
    const char* const name[3] = { "", "TEMPO", "" };
    const int lit[3] = { 0, 1, 0 };
    const float ms = v->tap_active ? v->tap_ms : v->knob_ms_prev;
    const int ims = (int)(ms + 0.5f);
    const float beat = (ms > 1.0f) ? (float)(s->clock * 1000.0 / (double)ms) : 0.0f;
    const float into = beat - (float)(int)beat;
    char t[16];
    sk_top(&s->cv, name, lit);
    if (into < 0.15f) ru_rect(&s->cv, 12, 18, 8, 8, RU_LIT);
    else              ru_frame(&s->cv, 12, 18, 8, 8, RU_LIT);
    snprintf(t, sizeof t, "%d MS", ims);
    ru_text_c(&s->cv, RU_FB, 64, 15, t, RU_LIT);
    snprintf(t, sizeof t, "%d BPM", ims > 0 ? 60000 / ims : 0);
    ru_text_c(&s->cv, RU_F5, 64, 33, t, RU_LIT);
    sk_bottom(&s->cv, "EXIT", "TAP", v->nav_was, v->validate_prev || into < 0.08f);
}

/* what switch 1 will do if it is let go now, and the cell filling while it
   is on its way to the favourites */
static const char* vs_nav_word(const Voice* v, const char* idle)
{
    if (!v->nav_was) return idle;
    return v->nav_stage == NAV_FAVS ? "FAVS" : v->nav_stage == NAV_BACK ? "PREV" : idle;
}
static void vs_nav_fill(VoiceScreen* s, const Voice* v)
{
    if (v->nav_was && v->nav_stage == NAV_BACK) sk_hold_fill(&s->cv, 0, v->nav_fill);
}

/* the favourites, walked with the feet: four lines, the slot pointed at lit */
#define VS_FAV_LINES 4
static void vs_fav_page(VoiceScreen* s, const Voice* v)
{
    int slot[N_USER], n = 0, at = 0;
    char head[16], lab[12];
    for (int u = 0; u < N_USER; ++u)
        if (fav_listed(v, u)) { if (u == v->fav_sel) at = n; slot[n++] = u; }
    snprintf(head, sizeof head, "FAV %d/%d", at + 1, n);
    {
        const char* const name[3] = { head, "FAVORITES", "" };
        const int lit[3] = { 0, 0, 0 };
        sk_top(&s->cv, name, lit);
    }
    int first = at - 1;
    if (first >= n - 3) first = n - VS_FAV_LINES;
    if (first < 0) first = 0;
    for (int i = 0; i < VS_FAV_LINES && first + i < n; ++i) {
        const int u = slot[first + i], y = SK_ROW_Y + i * SK_ROW_H, here = (u == v->fav_sel);
        char t[24];
        snprintf(t, sizeof t, "%d  %s", u + 1, program_label(v, N_PROGRAM + u, lab, sizeof(lab)));
        if (here) ru_rect(&s->cv, 0, y, RU_W, SK_ROW_H, RU_LIT);
        ru_text(&s->cv, RU_F5, 3, y + 1, t, !here);
        if (!v->user[u].filled) ru_text(&s->cv, RU_F4, 105, y + 2, "EMPTY", !here);
        else if (v->program == N_PROGRAM + u) ru_text(&s->cv, RU_F4, 97, y + 2, "PLAYING", !here);
    }
    {
        /* switch 2 goes to the favourite - or fills a slot that only has a name */
        const char* right = v->user[v->fav_sel].filled ? "GO" : "SAVE";
        const char* left = "NEXT";
        if (v->nav_was && v->nav_stage == NAV_FAVS) left = v->fav_fresh ? "FAVS" : "EXIT";
        else if (v->nav_was && v->nav_stage == NAV_BACK) left = "PREV";
        sk_bottom(&s->cv, left, right, v->nav_was && v->nav_stage != NAV_BACK, v->validate_prev);
        vs_nav_fill(s, v);
    }
}

static void vs_page_fx(VoiceScreen* s, const Voice* v)
{
    const int fx = v->fx_point, n = vs_nrows1(v, fx), plain = vs_nrows(fx);
    int sel = vs_sel_of(&v->scr, fx);
    char head[16], right[12];
    if (v->fav_mode) { vs_fav_page(s, v); return; }
    if (v->tap_mode) { vs_tap_page(s, v); return; }
    if (sel >= n) sel = n - 1;
    vs_row_head(head, sizeof head, sel, n);
    {
        const char* const name[3] = { head, sel == plain ? "LOCK" : vs_row_label[fx][sel], vs_dose_label[fx] };
        const int lit[3] = { 0, 0, 0 };
        sk_top(&s->cv, name, lit);
    }
    for (int i = 0, first = vs_first_line(sel, n); i < VS_LINES && first + i < n; ++i) {
        const int k = first + i, y = SK_ROW_Y + i * SK_ROW_H;
        if (k == plain) sk_line(&s->cv, y, "LOCK", lock_on(v, vs_fx_lock[fx]) ? "MINE" : "PROGRAM", k == sel);
        else vs_gauge_line(s, v, y, vs_row_label[fx][k], vs_rows[fx][k], k == sel);
    }
    vs_last_line(s, v, vs_dose_label[fx], vs_dose[fx]);
    vs_cut(right, fx_name[fx], 7, sizeof(right));
    sk_bottom(&s->cv, vs_nav_word(v, "NAV"), right, v->nav_was && v->nav_stage != NAV_BACK,
              v->sw_state[fx_switch[fx]] || v->validate_prev);
    vs_nav_fill(s, v);
    if (!v->fx_state) sk_badge(&s->cv, "FX OFF");
}

/* ------------------------------------------------------------ page 2 ---- */

/* the gate: the gauge is the threshold, the tick is the voice (or the hiss)
   now - set the threshold just right of where the tick sits in silence.
   The tick runs on a longer scale than the gauge (from 37 to 86, the gauge
   from 54 to 86): the two only meet at the top. That is how build 21 draws
   it. */
#define VS_TICK_X0   37
#define VS_TICK_RUN  49.0f
static void vs_gate_line(VoiceScreen* s, const Voice* v, int y, int here)
{
    const float lo = ctl_spec[CTL_GATE].min, hi = ctl_spec[CTL_GATE].max;
    const int off = param_read(v, CTL_GATE) <= lo + 0.5f;
    float lvl = lin_to_db(v->gate_meter > 1e-5f ? v->gate_meter : 1e-5f);
    if (lvl < lo) lvl = lo;
    if (lvl > hi) lvl = hi;
    sk_line(&s->cv, y, "GATE", off ? "OFF" : (v->gate_is_open ? "OPEN" : "SHUT"), here);
    sk_bar(&s->cv, SK_BAR_X, y + 1, SK_BAR_W, 7, off ? 0.0f : vs_frac(v, CTL_GATE));
    {
        const int x = VS_TICK_X0 + sk_round(VS_TICK_RUN * (lvl - lo) / (hi - lo));
        ru_rect(&s->cv, x - 1, y, 1, SK_ROW_H, RU_DARK);
        ru_rect(&s->cv, x, y, 1, SK_ROW_H, RU_LIT);
        ru_rect(&s->cv, x + 1, y, 1, SK_ROW_H, RU_DARK);
    }
}

static const char* vs_slot_text(const Voice* v, int u, char* buf, size_t cap)
{
    if (!v->user[u].filled) return "--";
    if (v->user[u].name[0] && !name_blank(v->user[u].name)) { copy_bounded(buf, cap, v->user[u].name); return buf; }
    return "(SON)";
}

/* SAVE TO: the six slots, the one that will be written lit */
static void vs_save_page(VoiceScreen* s, const Voice* v)
{
    const char* const name[3] = { "CHOOSE", "SAVE TO", "" };
    const int lit[3] = { 0, 1, 0 };
    sk_top(&s->cv, name, lit);
    for (int u = 0; u < N_USER; ++u) {
        const int x = (u % 2) * 64, y = SK_ROW_Y + (u / 2) * SK_ROW_H, on = (u == s->save_pick);
        char t[20], nm[12];
        snprintf(t, sizeof t, "U%d %s", u + 1, vs_slot_text(v, u, nm, sizeof nm));
        if (on) ru_rect(&s->cv, x, y, 63, SK_ROW_H, RU_LIT);
        ru_text(&s->cv, RU_F5, x + 2, y + 1, t, !on);
    }
    sk_bottom(&s->cv, "OK", "CANCEL", v->next_prev, v->browse_was);
}

/* the name of a favourite, a letter at a time */
static void vs_name_page(VoiceScreen* s, const Voice* v)
{
    const char* const name[3] = { "POSITION", "LETTER", "OK / NO" };
    const int lit[3] = { 0, 0, 0 };
    char pad[NAME_LEN + 1], t[16];
    int u = (v->program >= N_PROGRAM) ? v->program - N_PROGRAM : (int)(ctl_read(v, CTL_USER_SLOT) + 0.5f) - 1;
    if (u < 0) u = 0;
    if (u >= N_USER) u = N_USER - 1;
    sk_top(&s->cv, name, lit);
    name_pad(pad, v->page_buf);
    snprintf(t, sizeof t, "NAME U%d", u + 1);
    ru_text(&s->cv, RU_F5, 2, 11, t, RU_LIT);
    for (int i = 0; i < NAME_LEN; ++i) {
        const int x = 4 + i * 12;
        const char one[2] = { pad[i], 0 };
        if (pad[i] == ' ') ru_rect(&s->cv, x + 2, 31, 2, 2, RU_LIT);
        else ru_text(&s->cv, RU_FB, x, 20, one, RU_LIT);
        if (i == v->page_pos && ((s->tick >> 2) & 1)) ru_rect(&s->cv, x - 1, 34, 8, 2, RU_LIT);
    }
    for (int i = -4; i <= 4; ++i) {
        const int k = (v->page_letter + i + N_ALPHA * 2) % N_ALPHA, x = 14 + (i + 4) * 12;
        const char one[2] = { alpha[k] == ' ' ? '_' : alpha[k], 0 };
        if (i == 0) ru_rect(&s->cv, x - 2, 40, 10, 11, RU_LIT);
        ru_text(&s->cv, RU_F5, x, 41, one, i != 0);
    }
    sk_bottom(&s->cv, "OK", "CANCEL", v->next_prev, v->browse_was);
}

static void vs_page_sound(VoiceScreen* s, const Voice* v)
{
    const VsRow* rows[VS_ROWS2_MAX];
    const int n = vs_rows2(v, rows);
    char head[16], mid[16], buf[24], lab[12];
    int sel = s->row2;
    if (s->save_mode) { vs_save_page(s, v); return; }
    if (v->page_mode == 1) { vs_name_page(s, v); return; }
    if (sel >= n) sel = n - 1;
    if (sel < 0) sel = 0;
    vs_row_head(head, sizeof head, sel, n);
    copy_bounded(mid, sizeof mid, rows[sel]->label);
    if (rows[sel]->kind == 2 && rows[sel]->arg == CTL_GATE) {
        if (param_read(v, CTL_GATE) <= ctl_spec[CTL_GATE].min + 0.5f) copy_bounded(mid, sizeof mid, "GATE OFF");
        else vs_value_text(v, CTL_GATE, mid, sizeof mid);
    }
    {
        const char* const name[3] = { head, mid, "VOLUME" };
        const int lit[3] = { 0, 0, 0 };
        sk_top(&s->cv, name, lit);
    }
    if (s->list_t > 0.0) {
        /* the list of sounds, by family, while encoder 2 turns on PROGRAM */
        for (int i = -1; i <= 1; ++i) {
            const int idx = v->program + i, y = SK_ROW_Y + (i + 1) * SK_ROW_H;
            if (idx < 0 || idx >= N_PROGRAM + N_USER) continue;
            sk_line(&s->cv, y, vs_family(idx), program_label(v, idx, lab, sizeof(lab)), i == 0);
        }
    } else {
        for (int i = 0, first = vs_first_line(sel, n); i < VS_LINES && first + i < n; ++i) {
            const int k = first + i, y = SK_ROW_Y + i * SK_ROW_H, here = (k == sel);
            const VsRow* r = rows[k];
            switch (r->kind) {
            case 0:
                sk_line(&s->cv, y, "PROGRAM", program_label(v, v->program, lab, sizeof(lab)), here);
                break;
            case 1: {
                const int u = (v->program >= N_PROGRAM) ? v->program - N_PROGRAM : -1;
                if (u >= 0) copy_bounded(buf, sizeof(buf), (v->user[u].name[0] && !name_blank(v->user[u].name)) ? v->user[u].name : "--");
                else copy_bounded(buf, sizeof(buf), "TURN = EDIT");
                sk_line(&s->cv, y, "NAME", buf, here);
                break;
            }
            case 2:
                if (r->arg == CTL_GATE) vs_gate_line(s, v, y, here);
                else vs_gauge_line(s, v, y, r->label, r->arg, here);
                break;
            default:
                sk_line(&s->cv, y, r->label, lock_on(v, r->arg) ? "MINE" : "PROGRAM", here);
                break;
            }
        }
    }
    vs_last_line(s, v, "VOLUME", CTL_OUTPUT);
    {
        /* switch 1 kept down has opened SAVE TO: it says so until it is let go */
        const char* left = (v->next_prev && v->next_done) ? "SAVE" : "USER";
        const int lit_left = v->next_prev || v->program >= N_PROGRAM;
        if (v->browse_slot >= 1) {
            char t[16];
            snprintf(t, sizeof t, "> %s", program_label(v, N_PROGRAM + v->browse_slot - 1, lab, sizeof(lab)));
            sk_bottom(&s->cv, left, t, lit_left, 1);
        } else {
            sk_bottom(&s->cv, left, "BROWSE", lit_left, v->browse_was);
        }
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

static void vs_render(VoiceScreen* s, const Voice* v, int p)
{
    VsPage* pg = &s->page[p];
    ru_begin(&s->cv, pg->cur, NULL);
    if (p == VS_PAGE_FX) vs_page_fx(s, v); else vs_page_sound(s, v);
    if (s->msg_t > 0.0) sk_banner(&s->cv, s->msg_title, s->msg_body, -1.0f);
    if (pg->name_t > 0.0 && pg->name[0]) sk_name_tag(&s->cv, pg->name);
}

/* the name of a page as the web page left it: sixteen ports, a character each */
static void vs_name_read(const Voice* v, int p, char out[VS_NAME_N + 1])
{
    const int first = (p == VS_PAGE_FX) ? CTL_PN1_0 : CTL_PN2_0;
    int n = 0;
    for (; n < VS_NAME_N; ++n) {
        const int c = (int)(*v->ctl[first + n] + 0.5f);
        if (c < 32 || c > 126) break;
        out[n] = (char)c;
    }
    while (n > 0 && out[n - 1] == ' ') --n;
    out[n] = 0;
}

/* the tab comes up when the page appears and when its name changes - if PN_SHOW asks for it */
static void vs_name_watch(VsPage* pg, const Voice* v, int p, int fresh, double dt)
{
    char name[VS_NAME_N + 1];
    if (pg->name_t > 0.0) { pg->name_t -= dt; if (pg->name_t < 0.0) pg->name_t = 0.0; }
    vs_name_read(v, p, name);
    if (strcmp(name, pg->name)) {
        memcpy(pg->name, name, sizeof pg->name);
        pg->name_t = VS_NAME_S;
    }
    /* a page that appears: one picture more (measured on build 21) */
    if (fresh) pg->name_t = VS_NAME_S + VS_PERIOD_S;
    /* and never when the names are not asked for: turned off, a tab that is up goes at once */
    if (!(*v->ctl[CTL_PN_SHOW] > 0.5f)) pg->name_t = 0.0;
}

/* ------------------------------------------------------------ sending --- */

/* the byte columns of a band that differ from what the device has; 0 when none */
static int vs_band_span(const VsPage* pg, int band, int* c0, int* c1, int* y1)
{
    const int y0 = band * 8;
    int bw = ((int)pg->w + 7) / 8;
    *y1 = y0 + 8; *c0 = VS_STRIDE; *c1 = -1;
    if (*y1 > (int)pg->h) *y1 = (int)pg->h;
    if (bw > VS_STRIDE) bw = VS_STRIDE;
    for (int y = y0; y < *y1; y++)
        for (int c = 0; c < bw; c++)
            if (pg->cur[y * VS_STRIDE + c] != pg->dev[y * VS_STRIDE + c]) {
                if (c < *c0) *c0 = c;
                if (c > *c1) *c1 = c;
            }
    return *c1 >= 0;
}

static void vs_flush(VoiceScreen* s, VsPage* pg, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)pg->h + 7) / 8;
    uint8_t buf[8 * VS_STRIDE];
    if (nb > VS_H / 8) nb = VS_H / 8;

    /* A picture goes whole or waits. Sent band by band as the tokens came,
       a change shows as a wipe down the screen: the top of the new page
       over the bottom of the old one. So the price of everything that
       changed is worked out first, and when it cannot be paid yet nothing
       goes - unless it is more than the bucket ever holds, and then
       waiting would be for ever: that one goes in bands, as before. */
    if (!mandatory) {
        double total = 0.0;
        for (int band = 0; band < nb; band++) {
            int c0, c1, y1;
            if (vs_band_span(pg, band, &c0, &c1, &y1)) total += (double)((c1 - c0 + 1) * (y1 - band * 8));
        }
        if (pg->tokens < total && total <= VS_BUCKET) { pg->skipped++; return; }
    }

    for (int i = 0; i < nb; i++) {
        int band = (pg->band0 + i) % nb;
        int y0 = band * 8, y1, c0, c1;
        int bw = ((int)pg->w + 7) / 8, stride, cost, width;
        if (bw > VS_STRIDE) bw = VS_STRIDE;
        if (!vs_band_span(pg, band, &c0, &c1, &y1) && !mandatory) continue;
        if (mandatory) { c0 = 0; c1 = bw - 1; }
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

/* the clocks, and what the screen notices by itself */
static void vs_watch(VoiceScreen* s, const Voice* v, double dt)
{
    s->clock += dt;
    s->anim += dt;
    while (s->anim >= VS_ANIM_S) { s->anim -= VS_ANIM_S; s->tick++; }
    if (s->msg_t > 0.0)   { s->msg_t -= dt;   if (s->msg_t < 0.0)   s->msg_t = 0.0; }
    if (s->list_t > 0.0)  { s->list_t -= dt;  if (s->list_t < 0.0)  s->list_t = 0.0; }
    if (s->calm_t > 0.0)  { s->calm_t -= dt;  if (s->calm_t < 0.0)  s->calm_t = 0.0; }
    if (v->fx_point != s->fx_seen) {
        s->fx_seen = v->fx_point;
        s->calm_t  = VS_CALM_S;
    }
    if (v->page_mode == 1) s->list_t = 0.0;
}

/* LEFT OVER, kept because build 21 still does it: for VS_CALM_S after NAV
   has moved to another effect, page 1 is drawn again only every VS_MOVE_S
   instead of every VS_PERIOD_S. It dates from the time one effect slid
   out and the next slid in, and paced that slide; the slide is gone, the
   pace stayed. Nothing depends on it (see NOTES.md). */
static int vs_calm(const VoiceScreen* s)
{
    return s->calm_t > 0.0;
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
        vs_name_watch(pg, v, p, wh != pg->last, dt);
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
        if (p == VS_PAGE_FX && vs_calm(s) && !pg->virgin && pg->move_since < VS_MOVE_S) {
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


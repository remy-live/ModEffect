/* TRIO -- l'ecran en un seul widget plein ecran (BUILD31).

   Un seul widget « screen », declare ahw:fullscreen : 128 x 64, bandeau et
   bande des switches compris. Il ne depend d'AUCUN port : il lit l'etat du
   plugin et le dessine. Son dessin suit la machine a etats -- le pied change
   deja de mode, l'ecran n'a qu'a suivre -- d'ou un widget et non deux sous-
   pages a gerer.

   Disposition, fixe d'un mode a l'autre pour que l'oeil sache ou chercher :

     y  0- 6  bandeau : le mode en video inversee | l'etat | l'info (3/4:120)
     y  7     filet
     y  9-48  le corps, propre a chaque mode
     y 50     filet
     y 51-63  trois cases sous les trois switches : A = etat de la boucle,
              B = switch gauche, C = switch droit (choix de Remy, 2026-11-03).
              Deux lignes par case, comme le firmware : ce que fait l'appui,
              puis ce que fait la tenue ou la valeur.

   Les textes des switches et la ligne d'info viennent de sw_texts() et
   info_text(), les memes que pour les libelles du firmware : l'ecran dessine
   et l'ecran texte ne peuvent pas se contredire.

   Inclus depuis trio.c APRES Trio, sw_texts(), info_text(), lm(), src_pat()
   et STYLES. Pas de libm, pas d'allocation, boucles bornees.

   Envoi : modele du widget de courbe de l'EQ10. On dessine l'image voulue,
   on la compare a celle que l'appareil a deja, et on n'envoie que ce qui a
   change, par bandes de 8 lignes resserrees en colonnes d'octets. Un seau de
   jetons borne le debit ; la premiere image d'un affichage est obligatoire. */

#ifndef TRIO_SCREEN_H
#define TRIO_SCREEN_H

#include "trio-screen-types.h"
#include "ts_font.inc"

/* ------------------------------------------------------------ dessin ---- */

static void ts_px(TrioScreen* s, int x, int y, int ink)
{
    uint8_t* b;
    uint8_t m;
    if (x < 0 || y < 0 || x >= TS_W || y >= TS_H) return;
    b = &s->cur[y * TS_STRIDE + (x >> 3)];
    m = (uint8_t)(0x80u >> (x & 7));
    if (ink) *b |= m; else *b &= (uint8_t)~m;
}
static void ts_xor(TrioScreen* s, int x, int y)
{
    if (x < 0 || y < 0 || x >= TS_W || y >= TS_H) return;
    s->cur[y * TS_STRIDE + (x >> 3)] ^= (uint8_t)(0x80u >> (x & 7));
}
static void ts_fill(TrioScreen* s, int x, int y, int w, int h, int ink)
{
    int i, j;
    if (w <= 0 || h <= 0 || w > TS_W || h > TS_H) return;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) ts_px(s, x + i, y + j, ink);
}
static void ts_hline(TrioScreen* s, int x, int y, int w, int step)
{
    int i;
    if (step < 1) step = 1;
    for (i = 0; i < w && i < TS_W; i += step) ts_px(s, x + i, y, 1);
}
static void ts_vline(TrioScreen* s, int x, int y, int h, int step)
{
    int j;
    if (step < 1) step = 1;
    for (j = 0; j < h && j < TS_H; j += step) ts_px(s, x, y + j, 1);
}
static void ts_rect(TrioScreen* s, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    ts_hline(s, x, y, w, 1); ts_hline(s, x, y + h - 1, w, 1);
    ts_vline(s, x, y, h, 1); ts_vline(s, x + w - 1, y, h, 1);
}

static int ts_len(const char* t)
{
    int n = 0;
    while (t && t[n] && n < 40) n++;
    return n;
}
/* largeur en pixels d'un texte a l'echelle k (le dernier blanc ne compte pas) */
static int ts_textw(const char* t, int k)
{
    int n = ts_len(t);
    return n ? (n * 4 - 1) * k : 0;
}
/* un texte a l'echelle k : 1 = la police du firmware, 2 et 3 = lisible debout.
   ink 0 ecrit en noir, pour les bandeaux inverses. S'arrete a maxw pixels. */
static int ts_text(TrioScreen* s, int x, int y, const char* t, int k, int ink, int maxw)
{
    int x0 = x;
    if (!t) return x;
    for (; *t; t++) {
        int c = (unsigned char)*t, r, q;
        const unsigned char* g;
        if (c >= 'a' && c <= 'z') c -= 32;             /* l'ecran est en capitales */
        if (c < 32 || c > 95) c = 32;                  /* les accents ne se dessinent pas */
        if (maxw > 0 && (x - x0) + 3 * k > maxw) break;
        g = TS_FONT[c - 32];
        for (r = 0; r < 5; r++)
            for (q = 0; q < 3; q++)
                if (g[r] & (4u >> q)) ts_fill(s, x + q * k, y + r * k, k, k, ink);
        x += 4 * k;
    }
    return x;
}
static void ts_ctext(TrioScreen* s, int cx, int y, const char* t, int k, int ink, int maxw)
{
    int w = ts_textw(t, k);
    if (maxw > 0 && w > maxw) w = maxw;
    ts_text(s, cx - w / 2, y, t, k, ink, maxw);
}
static void ts_rtext(TrioScreen* s, int xr, int y, const char* t, int k, int ink)
{
    ts_text(s, xr - ts_textw(t, k) + 1, y, t, k, ink, 0);
}

static void ts_num(char* b, unsigned v)
{
    char tmp[8];
    int n = 0, k = 0;
    do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 7);
    while (n) b[k++] = tmp[--n];
    b[k] = 0;
}
static void ts_cat(char* d, const char* a, int cap)
{
    int n = ts_len(d), k = 0;
    while (a[k] && n < cap - 1) d[n++] = a[k++];
    d[n] = 0;
}

/* ------------------------------------------------------------ etat ------ */

static int ts_hit(const Trio* t, int snd, int st)
{
    if (st < 0) return 0;
    if (lm(t) == M_RYTHME) {
        if (snd >= NSND) return 0;
        return (STYLES[t->style].pat[st % STEPS_PER_BAR] >> snd) & 1u;
    }
    return st < t->total_steps && src_pat(t)[snd][st] != 0;
}

/* les pistes montrees : la regle de l'ecran web (gui_out), pour que les deux
   montrent les memes lignes dans le meme ordre */
static int ts_lanes(const Trio* t, int* lanes, int max)
{
    int n = 0, i, k;
    if (lm(t) == M_RYTHME) {
        uint16_t used = 0;
        for (k = 0; k < STEPS_PER_BAR; k++) used |= STYLES[t->style].pat[k];
        for (i = 0; i < NSND && n < max; i++)
            if (used & (uint16_t)(1u << i)) lanes[n++] = i;
    } else {
        const PatRow* P = src_pat(t);
        if (lm(t) == M_SEQ) lanes[n++] = t->inst_l;      /* le son du pied d'abord */
        for (i = 0; i < NSND && n < max; i++) {
            if (lm(t) == M_SEQ && i == t->inst_l) continue;
            for (k = 0; k < t->total_steps; k++) if (P[i][k]) { lanes[n++] = i; break; }
        }
    }
    return n;
}

static const char* ts_mode_tag(const Trio* t)
{
    if (t->sub == SUB_SELECT) return "CHOIX";
    if (t->sub == SUB_PAIRE) return "PAIRE";
    if (t->mode == M_SEQ && t->sub == SUB_TRANSPORT) return "TRANSPORT";
    switch (t->mode) {
    case M_PERCU: return "PERCU";
    case M_SEQ:   return "SEQ";
    case M_RYTHME: return "RYTHMES";
    default:      return "FAVORIS";
    }
}
static const char* ts_mode_short(int m)
{
    return m == M_PERCU ? "PERCU" : m == M_SEQ ? "SEQ" : m == M_RYTHME ? "RYTHM" : "FAV";
}

/* nom court d'un son, a 5 signes pour la colonne des pistes */
static void ts_short(char* d, const char* name, int max)
{
    int n = 0;
    while (name[n] && name[n] != ' ' && n < max) { d[n] = name[n]; n++; }
    d[n] = 0;
}

/* ------------------------------------------------------------ morceaux -- */

static void ts_header(TrioScreen* s, const Trio* t, const char* mid)
{
    char info[16];
    const char* tag = ts_mode_tag(t);
    int tw = ts_textw(tag, 1) + 3;
    ts_fill(s, 0, 0, tw, 7, 1);
    ts_text(s, 2, 1, tag, 1, 0, 0);
    info_text(t, info);
    if (t->msg_t > 0.0 && t->msg) {          /* un message bref : en inverse, a sa place */
        int w = ts_textw(info, 1) + 3;
        ts_fill(s, 128 - w, 0, w, 7, 1);
        ts_rtext(s, 126, 1, info, 1, 0);
    } else ts_rtext(s, 127, 1, info, 1, 1);
    if (mid && *mid) {
        int xr = 127 - ts_textw(info, 1) - 4;
        int w = ts_textw(mid, 1);
        int cx = (tw + 1 + xr) / 2;
        if (cx - w / 2 > tw + 2 && cx + w / 2 < xr) ts_ctext(s, cx, 1, mid, 1, 1, 0);
    }
    ts_hline(s, 0, 7, TS_W, 1);
}

/* une case de la bande du bas : deux lignes centrees, inversee a l'appui */
static void ts_cell(TrioScreen* s, int x0, int w, const char* a, const char* b, int lit)
{
    if (lit) ts_fill(s, x0, 51, w, 13, 1);
    ts_ctext(s, x0 + w / 2, 52, a, 1, !lit, w - 2);
    ts_ctext(s, x0 + w / 2, 58, b, 1, !lit, w - 2);
}

static void ts_footer(TrioScreen* s, const Trio* t)
{
    SwTexts o;
    char a1[16], a2[16], nb[8];
    int spbar = t->spbar > 0 ? t->spbar : 16;
    int bars = t->total_steps / spbar;
    int cs = t->cur_step < 0 ? 0 : t->cur_step;

    sw_texts(t, &o);
    if (bars < 1) bars = 1;
    a1[0] = a2[0] = 0;
    /* case A : ou en est la boucle, et ce qui va changer */
    if (t->running) {
        int beat = ((cs % spbar) / (t->spb > 0 ? t->spb : 4)) + 1;
        ts_cat(a1, "M", 16); ts_num(nb, (unsigned)(cs / spbar + 1)); ts_cat(a1, nb, 16);
        ts_cat(a1, "/", 16); ts_num(nb, (unsigned)bars); ts_cat(a1, nb, 16);
        ts_cat(a1, " T", 16); ts_num(nb, (unsigned)beat); ts_cat(a1, nb, 16);
    } else if (t->arm_at > 0.0 || t->countin > 0) ts_cat(a1, "DECOMPTE", 16);
    else ts_cat(a1, t->mode == M_PERCU && !t->tempo_set ? "" : "ARRET", 16);
    if (t->pend_mode >= 0 && t->pend_mode != t->mode) {
        ts_cat(a2, "PUIS ", 16); ts_cat(a2, ts_mode_short(t->pend_mode), 16);
    } else if (t->sync_src == 1) ts_cat(a2, "SYNC MIDI", 16);
    else if (t->sync_src == 2) ts_cat(a2, "SYNC CV", 16);
    else if (t->mode == M_PERCU && t->running) ts_cat(a2, lm(t) == M_SEQ ? "SEQ" : "BOUCLE", 16);

    ts_hline(s, 0, TS_FOOT_Y, TS_W, 1);
    ts_vline(s, 42, 51, 13, 1);
    ts_vline(s, 85, 51, 13, 1);
    ts_cell(s, 0, 42, a1, a2, 0);
    if (o.has_l) ts_cell(s, 43, 42, o.ll, o.lv, s->fl_l > 0.0);
    if (o.has_r) ts_cell(s, 86, 42, o.rl, o.rv, s->fl_r > 0.0);
}

/* nom court a 4 signes pour la colonne des pistes (choix du 2026-11-04) */
static void ts_short4(char* d, const char* name)
{
    static const char* const map[][2] = {
        { "KICK AC", "KCAC" }, { "STOMP", "STMP" }, { "SNARE", "SNAR" },
        { "SIDESTK", "SIDE" }, { "TAMBOUR", "TAMB" }, { "TAMB 2", "TMB2" },
        { "MARACA", "MARA" }, { "HATLOFI", "HLOF" }, { "COWBELL", "COWB" },
        { "CRASH", "CRSH" }, { "DOIGTS", "DOIG" }
    };
    int i;
    for (i = 0; i < (int)(sizeof(map) / sizeof(map[0])); i++)
        if (strcmp(name, map[i][0]) == 0) { ts_short(d, map[i][1], 4); return; }
    ts_short(d, name, 4);
}

/* La grille en CARRES (maquette du 2026-11-04) : le nom du son devant, un
   carre par pas, vide = un cadre, coup = plein, les pas groupes par temps.
   La tete de lecture : toute la colonne du pas en cours en inverse, du filet
   du haut jusqu'au filet du bas -- la seule zone blanche de la largeur. */
#define TS_NAMEW 19
static void ts_grid(TrioScreen* s, const Trio* t, int y0, int maxl, int mark_first)
{
    int lanes[6], nl, l, k, b;
    int spbar = t->spbar > 0 ? t->spbar : 16;
    int spb = t->spb > 0 ? t->spb : 4;
    int cs = t->cur_step;
    int bar = (cs < 0 ? 0 : cs) / spbar;
    int vis = spbar, win0 = 0, nbeats, gap, c, ph = -1;
    int avail_w = TS_W - TS_NAMEW, avail_h;
    int xs[48];

    if (maxl > 6) maxl = 6;
    nl = ts_lanes(t, lanes, maxl);
    if (nl == 0 && lm(t) == M_SEQ) { lanes[0] = t->inst_l; nl = 1; }
    while (vis > 16) vis = (vis + 1) / 2;          /* 6/4, 12/4 : la grille glisse */
    if (vis < spbar) {
        int in_bar = (cs < 0 ? 0 : cs) - bar * spbar;
        win0 = (in_bar / vis) * vis;
    }
    nbeats = (vis + spb - 1) / spb;
    gap = spb >= 4 ? 3 : 2;
    /* le plus grand carre qui tient en largeur ET en hauteur */
    avail_h = (TS_FOOT_Y - 1) - y0 - 7;            /* 7 lignes pour les chiffres */
    for (c = 6; c > 3; c--) {
        int w = vis * (c + 1) + (nbeats - 1) * gap;
        if (w <= avail_w && maxl * (c + 2) <= avail_h + 2) break;
    }
    {
        int w = vis * (c + 1) + (nbeats - 1) * gap - 1;
        int x0 = TS_NAMEW + (avail_w - w) / 2;
        for (k = 0; k < vis && k < 48; k++) xs[k] = x0 + k * (c + 1) + ((win0 + k) / spb - win0 / spb) * gap;
    }
    if (t->running && cs >= 0) {
        int k2 = cs - bar * spbar - win0;
        if (k2 >= 0 && k2 < vis) ph = k2;
    }
    if (ph >= 0) ts_fill(s, xs[ph] - 1, y0 - 2, c + 2, TS_FOOT_Y - (y0 - 2), 1);

    for (l = 0; l < nl; l++) {
        char nm[8];
        int y = y0 + l * (c + 2);
        int snd = lanes[l];
        ts_short4(nm, snd_of(snd)->name);
        if (mark_first && l == 0) {                    /* le son du pied, en inverse */
            ts_fill(s, 0, y - 1, 17, c + 2, 1);
            ts_text(s, 1, y + (c - 5) / 2, nm, 1, 0, 16);
        } else ts_text(s, 1, y + (c - 5) / 2, nm, 1, 1, 16);
        for (k = 0; k < vis; k++) {
            int st = bar * spbar + win0 + k;
            int ink = (k == ph) ? 0 : 1;
            if (win0 + k >= spbar) break;
            if (ts_hit(t, snd, st)) ts_fill(s, xs[k], y, c, c, ink);
            else {
                int i;
                for (i = 0; i < c; i++) {
                    ts_px(s, xs[k] + i, y, ink); ts_px(s, xs[k] + i, y + c - 1, ink);
                    ts_px(s, xs[k], y + i, ink); ts_px(s, xs[k] + c - 1, y + i, ink);
                }
            }
        }
    }
    /* les chiffres des temps, sauf sous la colonne de la tete */
    {
        int yr = y0 + nl * (c + 2) + 1;
        for (b = 0; b < nbeats; b++) {
            int k0 = b * spb - (win0 % spb);
            char d[8];
            int x;
            if (k0 < 0 || k0 >= vis) continue;
            x = xs[k0];
            if (ph >= 0 && x + 3 >= xs[ph] - 1 && x <= xs[ph] + c) continue;
            ts_num(d, (unsigned)(win0 / spb + b + 1));
            ts_text(s, x, yr, d, 1, 1, 0);
        }
    }
}

/* la barre d'avancement de la boucle, avec ses temps */
static void ts_loopbar(TrioScreen* s, const Trio* t, int x, int y, int w, int h)
{
    int spbar = t->spbar > 0 ? t->spbar : 16;
    int spb = t->spb > 0 ? t->spb : 4;
    int total = t->total_steps > 0 ? t->total_steps : spbar;
    int inner = w - 2, n, k;
    double f = t->running ? t->step_pos / (double)total : 0.0;
    if (f < 0.0) f = 0.0;
    if (f > 1.0) f = 1.0;
    ts_rect(s, x, y, w, h);
    n = (int)(f * (double)inner);
    if (n > 0) ts_fill(s, x + 1, y + 1, n, h - 2, 1);
    for (k = spb; k < total; k += spb) {              /* les temps, puis les mesures */
        int tx = x + 1 + (int)((double)inner * (double)k / (double)total);
        int big = (k % spbar) == 0, j;
        for (j = big ? y + 1 : y + h - 3; j < y + h - 1; j++) {
            if (tx - x - 1 < n) ts_px(s, tx, j, 0); else ts_px(s, tx, j, 1);
        }
    }
}

static void ts_banner(TrioScreen* s, const char* m)
{
    int k = ts_textw(m, 2) <= 112 ? 2 : 1;
    int w = ts_textw(m, k) + 10, h = k == 2 ? 16 : 11;
    int x = (TS_W - w) / 2, y = 21;
    if (w > TS_W) { w = TS_W; x = 0; }
    ts_fill(s, x - 1, y - 1, w + 2, h + 2, 0);        /* une marge noire autour */
    ts_fill(s, x, y, w, h, 1);
    ts_ctext(s, TS_W / 2, y + (h - 5 * k) / 2, m, k, 0, w - 4);
}

/* ------------------------------------------------------------ corps ----- */

static void ts_body_percu(TrioScreen* s, const Trio* t)
{
    char b[16];
    if (t->sub == SUB_PAIRE) {
        /* deux sons, un par pied : la case qui frappe s'allume */
        int lit;
        lit = s->fl_l > 0.0;
        if (lit) ts_fill(s, 0, 10, 63, 22, 1); else ts_rect(s, 0, 10, 63, 22);
        ts_ctext(s, 31, 13, "GAUCHE", 1, !lit, 0);
        ts_ctext(s, 31, 21, snd_of(t->inst_l)->name, 2, !lit, 60);
        lit = s->fl_r > 0.0;
        if (lit) ts_fill(s, 65, 10, 63, 22, 1); else ts_rect(s, 65, 10, 63, 22);
        ts_ctext(s, 96, 13, "DROIT", 1, !lit, 0);
        ts_ctext(s, 96, 21, snd_of(t->inst_r)->name, 2, !lit, 60);
    } else {
        /* le son du pied gauche, en tres grand ; le suivant a droite */
        int lit = s->fl_l > 0.0;
        int nx = next_active(t, t->inst_l);
        const char* nm = snd_of(t->inst_l)->name;
        int k = ts_textw(nm, 3) <= 124 ? 3 : 2;
        if (lit) ts_fill(s, 0, 9, TS_W, 21, 1); else ts_rect(s, 0, 9, TS_W, 21);
        ts_ctext(s, 64, 12 + (k == 3 ? 0 : 3), nm, k, !lit, 124);
        b[0] = 0;
        ts_cat(b, "SUIVANT ", 16);
        ts_cat(b, snd_of(nx)->name, 16);
        ts_rtext(s, 127, 32, b, 1, 1);
        if (t->inst_mute[t->inst_l]) ts_text(s, 0, 32, "COUPE", 1, 1, 0);
        else {
            char v[8];
            b[0] = 0; ts_cat(b, "VOL ", 16);
            ts_num(v, (unsigned)(t->inst_vol[t->inst_l] * 100.0f + 0.5f));
            ts_cat(b, v, 16);
            ts_text(s, 0, 32, b, 1, 1, 0);
        }
    }
    /* la boucle qui continue sous les frappes */
    if (t->running) {
        const char* nm = lm(t) == M_RYTHME ? STYLES[t->style].name
                       : lm(t) == M_FAV ? FAV_NAMES[t->fav_cur < 0 ? 0 : t->fav_cur] : "SEQ";
        ts_short(b, nm, 7);
        ts_text(s, 0, 41, b, 1, 1, 0);
        ts_loopbar(s, t, 32, 40, 96, 7);
    }
}

static void ts_body_select(TrioScreen* s, const Trio* t)
{
    /* une liste qui defile, le choix au milieu en grand et en inverse */
    int items[5], i, n;
    int player = t->mode != M_PERCU;
    char b[16];
    if (player) {
        int nmax = t->mode == M_FAV ? NFAV : NSTYLES;
        items[2] = t->sel_val;
        items[3] = item_next(t, items[2]);
        items[4] = item_next(t, items[3]);
        /* les precedents : celui dont le suivant est le courant */
        for (n = 1; n >= 0; n--) {
            int want = items[n + 1], j, found = want;
            for (j = 0; j < nmax; j++) if (item_ok(t, j) && item_next(t, j) == want && j != want) { found = j; break; }
            items[n] = found;
        }
    } else {
        for (i = 0; i < 5; i++) items[i] = (t->sel_val + i - 2 + NSND * 2) % NSND;
    }
    for (i = 0; i < 5; i++) {
        static const int ys[5] = { 9, 16, 25, 38, 44 };
        if (player) item_name(t, items[i], b);
        else { b[0] = 0; ts_cat(b, snd_of(items[i])->name, 16); }
        if (i != 2 && items[i] == items[2]) continue;     /* liste plus courte que 5 */
        if (i == 2) {
            ts_fill(s, 0, 23, TS_W, 13, 1);
            ts_ctext(s, 64, 25, b, 2, 0, 124);
        } else ts_ctext(s, 64, ys[i], b, 1, 1, 0);
    }
    /* le premier choix deja fait reste en vue pendant le second */
    if (t->sel_stage == 1) {
        b[0] = 0;
        if (player) { char c[16]; ts_cat(b, t->mode == M_FAV ? "A " : "1 ", 16); item_name(t, *pair_a((Trio*)t), c); ts_cat(b, c, 16); }
        else { ts_cat(b, "1 ", 16); ts_cat(b, snd_of(t->inst_l)->name, 16); }
        ts_text(s, 0, 9, b, 1, 1, 0);
    }
}

static void ts_body_seq_setup(TrioScreen* s, const Trio* t)
{
    /* avant que ca parte : le tempo en tres grand, les temps, la longueur */
    char b[8];
    int num = t->spbar / (t->spb > 0 ? t->spb : 4), i, bw, gap, x;
    int bars = bars_of(t);
    static const int choices[4] = { 1, 2, 4, 8 };
    if (t->learn == 1) ts_text(s, 2, 12, "2E", 3, 1, 0);
    else if (t->tempo_set || t->sync_src) {
        ts_num(b, (unsigned)(clampf(t->tempo, 40.0f, 200.0f) + 0.5f));
        ts_text(s, 2, 12, b, 3, 1, 0);
    } else ts_text(s, 2, 12, "TAP", 3, 1, 0);
    ts_text(s, 2, 29, t->learn == 1 ? "COUP" : "BPM", 1, 1, 0);
    /* une case par temps de la mesure, la premiere marquee */
    if (num < 1) num = 1;
    if (num > 12) num = 12;
    gap = num <= 4 ? 3 : 2;
    bw = (76 - gap * (num - 1)) / num;
    if (bw > 13) bw = 13;
    for (i = 0; i < num; i++) {
        x = 50 + i * (bw + gap);
        if (i == 0 && t->learn >= 1) ts_fill(s, x, 11, bw, 13, 1);
        else ts_rect(s, x, 11, bw, 13);
        if (i == 0 && t->learn < 1) ts_fill(s, x + bw / 2 - 1, 16, 2, 3, 1);   /* le temps 1 */
    }
    {
        char sig[12], d[4];
        sig[0] = 0;
        ts_num(d, (unsigned)num); ts_cat(sig, d, 12); ts_cat(sig, "/", 12);
        ts_num(d, (unsigned)(t->spb == 2 ? 8 : 4)); ts_cat(sig, d, 12);
        ts_text(s, 50, 27, sig, 1, 1, 0);
        ts_rtext(s, 127, 27, "TEMPS", 1, 1);
    }
    ts_hline(s, 0, 34, TS_W, 2);
    ts_text(s, 0, 39, "MESURES", 1, 1, 0);
    for (i = 0; i < 4; i++) {
        x = 32 + i * 14;
        ts_num(b, (unsigned)choices[i]);
        if (choices[i] == bars) { ts_fill(s, x, 37, 11, 9, 1); ts_text(s, x + 4, 39, b, 1, 0, 0); }
        else { ts_rect(s, x, 37, 11, 9); ts_text(s, x + 4, 39, b, 1, 1, 0); }
    }
}

static void ts_body_player(TrioScreen* s, const Trio* t)
{
    /* RYTHMES et FAVORIS : le nom en grand, le motif dessous */
    char b[16], c[16];
    int y;
    if (t->sub == SUB_PAIRE) {
        int a = *pair_a((Trio*)t), bb = *pair_b((Trio*)t);
        int la = t->running && item_cur(t) == a, lb = t->running && item_cur(t) == bb;
        item_name(t, a, b); item_name(t, bb, c);
        if (la) ts_fill(s, 0, 9, 63, 11, 1); else ts_rect(s, 0, 9, 63, 11);
        ts_ctext(s, 31, 12, b, 1, !la, 60);
        if (lb) ts_fill(s, 65, 9, 63, 11, 1); else ts_rect(s, 65, 9, 63, 11);
        ts_ctext(s, 96, 12, c, 1, !lb, 60);
        y = 22;
    } else {
        if (t->mode == M_FAV && !fav_ok(t)) {
            ts_ctext(s, 64, 20, "AUCUN FAVORI", 1, 1, 0);
            ts_ctext(s, 64, 30, "SAUVER DEPUIS SEQ", 1, 1, 0);
            return;
        }
        item_name(t, item_cur(t), b);
        ts_text(s, 0, 10, b, 2, 1, 0);
        if (pv(t, P_ACC_ON) > 0.5f) {               /* la tonalite de l'accompagnement */
            int key = (int)clampf(pv(t, P_KEY), 0.0f, (float)(NKEYS - 1));
            c[0] = 0;
            ts_cat(c, KEY_NAME[key % 12], 16);
            if (key >= 12) ts_cat(c, "M", 16);
            ts_rtext(s, 127, 10, c, 1, 1);
            ts_rtext(s, 127, 16, GRIDS[(int)clampf(pv(t, P_ACC_STYLE), 0.0f, (float)(NACC - 1))].name, 1, 1);
        }
        y = 22;
    }
    ts_grid(s, t, y + 1, 3, 0);
}

/* L'ecran des REGLAGES (maquette du 2026-11-04) : il vient des que l'on
   tourne l'encodeur 1 ou 2, et s'en va 3 s apres le dernier cran. Cinq
   lignes, celle qu'on regle en inverse, un ascenseur a droite. Les switches
   gardent leur role et leurs libelles en bas : on peut frapper en reglant. */
static void ts_settings(TrioScreen* s, const Trio* t)
{
    char b[16], v[16], d[8];
    int top, r, sel = t->nav_sel;
    /* bandeau */
    ts_fill(s, 0, 0, ts_textw("REGLAGES", 1) + 3, 7, 1);
    ts_text(s, 2, 1, "REGLAGES", 1, 0, 0);
    b[0] = 0;
    ts_num(d, (unsigned)(sel + 1)); ts_cat(b, d, 16); ts_cat(b, "/", 16);
    ts_num(d, (unsigned)NAV_N); ts_cat(b, d, 16);
    ts_rtext(s, 127, 1, b, 1, 1);
    if (NAV[sel].kind >= NK_SND_PCT && NAV[sel].kind <= NK_SND_ON) {   /* quel son on regle */
        ts_ctext(s, 64, 1, snd_of(t->nav_snd)->name, 1, 1, 0);
    }
    ts_hline(s, 0, 7, TS_W, 1);
    top = sel - 2;
    if (top > NAV_N - 5) top = NAV_N - 5;
    if (top < 0) top = 0;
    for (r = 0; r < 5 && top + r < NAV_N; r++) {
        int i = top + r, y = 9 + r * 8;
        nav_value(t, i, v);
        if (i == sel) {
            ts_fill(s, 0, y, 123, 8, 1);
            ts_text(s, 2, y + 1, NAV[i].name, 1, 0, 0);
            ts_rtext(s, 120, y + 1, v, 1, 0);
        } else {
            ts_text(s, 2, y + 1, NAV[i].name, 1, 1, 0);
            ts_rtext(s, 120, y + 1, v, 1, 1);
        }
    }
    /* l'ascenseur */
    {
        int h = 40 * 5 / NAV_N, y;
        if (h < 4) h = 4;
        y = 9 + (40 - h) * top / (NAV_N - 5 > 0 ? NAV_N - 5 : 1);
        ts_vline(s, 126, 9, 40, 2);
        ts_fill(s, 125, y, 3, h, 1);
    }
}

/* ------------------------------------------------------------ image ----- */

static void ts_render(TrioScreen* s, const Trio* t)
{
    char mid[16];
    int spbar = t->spbar > 0 ? t->spbar : 16;
    int bars = t->total_steps / spbar;
    int cs = t->cur_step < 0 ? 0 : t->cur_step;

    memset(s->cur, 0, TS_BYTES);
    if (bars < 1) bars = 1;
    mid[0] = 0;
    if (t->sub == SUB_SELECT) {
        if (t->mode == M_PERCU) ts_cat(mid, t->sel_stage == 0 ? "SON 1" : "SON 2", 16);
        else if (t->mode == M_FAV) ts_cat(mid, t->sel_stage == 0 ? "FAV A" : "FAV B", 16);
        else ts_cat(mid, t->sel_stage == 0 ? "STYLE 1" : "STYLE 2", 16);
    } else if (lm(t) != M_PERCU && (t->running || t->tempo_set) && t->mode != M_PERCU) {
        /* les mesures, une case par mesure, la courante pleine */
        char d[8];
        ts_cat(mid, "M", 16);
        ts_num(d, (unsigned)(cs / spbar + 1)); ts_cat(mid, d, 16);
        ts_cat(mid, "/", 16);
        ts_num(d, (unsigned)bars); ts_cat(mid, d, 16);
    }
    if (t->nav_show > 0.0) {                     /* BUILD38 : les reglages aux encodeurs */
        ts_settings(s, t);
        ts_footer(s, t);
        return;
    }
    ts_header(s, t, mid);

    if (t->sub == SUB_SELECT) ts_body_select(s, t);
    else if (t->mode == M_PERCU) ts_body_percu(s, t);
    else if (t->mode == M_SEQ) {
        if (!t->running && !t->tempo_set && !t->sync_src && t->sub == SUB_MAIN) ts_body_seq_setup(s, t);
        else ts_grid(s, t, TS_BODY_Y + 2, 4, t->sub != SUB_TRANSPORT);
    } else ts_body_player(s, t);

    ts_footer(s, t);
}

/* ------------------------------------------------------------ envoi ----- */

/* Les bandes de 8 lignes qui ont change, chacune resserree en colonnes
   d'octets, payees au jeton. Une bande qu'on ne peut pas payer reste due :
   on reprendra par elle au tour suivant, pour qu'aucune ne soit affamee. */
static void ts_flush(TrioScreen* s, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = (int)(s->h + 7) / 8, i;
    uint8_t buf[8 * TS_STRIDE];
    if (nb > TS_H / 8) nb = TS_H / 8;
    for (i = 0; i < nb; i++) {
        int band = (s->band0 + i) % nb;
        int y0 = band * 8, y1 = y0 + 8, y, c, c0 = TS_STRIDE, c1 = -1;
        int bw = ((int)s->w + 7) / 8, stride, cost, width;
        if (y1 > (int)s->h) y1 = (int)s->h;
        if (bw > TS_STRIDE) bw = TS_STRIDE;
        if (mandatory) { c0 = 0; c1 = bw - 1; }   /* contenu inconnu : tout, sans comparer */
        else for (y = y0; y < y1; y++)
            for (c = 0; c < bw; c++)
                if (s->cur[y * TS_STRIDE + c] != s->dev[y * TS_STRIDE + c]) {
                    if (c < c0) c0 = c;
                    if (c > c1) c1 = c;
                }
        if (c1 < 0) continue;
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (double)cost > s->tokens) {
            s->band0 = band;                  /* due : on reprend ici */
            s->skipped++;
            return;
        }
        s->tokens -= (double)cost;
        if (s->tokens < 0.0) s->tokens = 0.0;
        for (y = y0; y < y1; y++)
            memcpy(buf + (y - y0) * stride, s->cur + y * TS_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)s->w) width = (int)s->w - c0 * 8;
        s->draw->draw_bitmap(s->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0,
                             (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (y = y0; y < y1; y++)
            memcpy(s->dev + y * TS_STRIDE + c0, s->cur + y * TS_STRIDE + c0, (size_t)stride);
        s->sends++;
        s->bytes += (uint32_t)cost;
    }
    s->band0 = 0;
}

static int ts_visible(const TrioScreen* s)
{
    return s->draw && __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE) != NULL;
}

/* Depuis run(), a chaque bloc, apres update_screen() (qui fait vivre les
   minuteries des messages). Une poignee neuve = un affichage neuf : tout
   est a redessiner, et c'est ICI qu'on l'apprend, pas dans widget_shown(),
   pour que l'image et sa copie ne soient touchees que par run(). */
static void ts_tick(TrioScreen* s, const Trio* t, double dt)
{
    ALABS_HMI_Widget wh;
    if (!s->draw) return;
    wh = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (!wh) { s->last = NULL; return; }
    if (wh != s->last) {
        s->last = wh;
        s->w = s->pw; s->h = s->ph;
        memset(s->dev, 0, TS_BYTES);        /* sans valeur : la premiere image part entiere */
        s->virgin = 1;
        s->band0 = 0;
        s->hl_prev = t->hits_l; s->hr_prev = t->hits_r;
    }

    /* l'allumage des cases suit les compteurs d'appuis du pied */
    if (t->hits_l != s->hl_prev) { s->hl_prev = t->hits_l; s->fl_l = TS_FLASH_S; }
    if (t->hits_r != s->hr_prev) { s->hr_prev = t->hits_r; s->fl_r = TS_FLASH_S; }
    if (s->fl_l > 0.0) s->fl_l -= dt;
    if (s->fl_r > 0.0) s->fl_r -= dt;
    s->clock += dt;

    s->tokens += dt * TS_RATE_BPS;
    if (s->tokens > TS_BUCKET) s->tokens = TS_BUCKET;
    s->since += dt;
    if (s->since < TS_PERIOD_S && !s->virgin) return;
    s->since = 0.0;

    ts_render(s, t);
    s->frames++;
    ts_flush(s, wh, s->virgin);         /* la premiere image est due */
    s->virgin = 0;
}

/* ------------------------------------------------------------ hote ------ */

/* fil non temps reel : la poignee est publiee EN DERNIER */
static void ts_shown(TrioScreen* s, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area)
{
    uint16_t w = TS_W, h = TS_H;
    if (!wh) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) {
        w = area->width; h = area->height;
    }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > TS_W) w = TS_W;
    if (h > TS_H) h = TS_H;
    s->pw = w; s->ph = h;
    __atomic_store_n(&s->handle, wh, __ATOMIC_RELEASE);
}

static void ts_hidden(TrioScreen* s, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&s->handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
}

#endif /* TRIO_SCREEN_H */

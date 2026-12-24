/* Finisher -- l'écran dessiné (128 x 64, une page du Dwarf).
 *
 * Deux pages, le pied 1 passe de l'une à l'autre :
 *   ROUTE  qui va où : les deux entrées, les deux voies A et B, les deux sorties, le schéma du routage ;
 *          une jauge à chaque prise. Encodeur 1 : le routage ; 2 : la prise ; 3 : son niveau.
 *   TONE   les réglages de la voie en main, trois lignes à la fois, et MAGIC toujours visible en bas.
 *          Encodeur 1 : la ligne ; 2 : sa valeur ; 3 : MAGIC.
 * Le pied 2 est MATCH sur les deux pages.
 *
 * Écrit sur le kit commun (remy-ui.h, stage-kit.h). La mécanique d'envoi (bandes de 8 lignes payées en
 * jetons, « une image part entière ou attend »), l'onglet du nom de la page et la cadence sont ceux de
 * TRIO et de Voice. Inclus par plugin.c après la structure Finisher.
 */
#ifndef FIN_SCREEN_H
#define FIN_SCREEN_H
#include "stage-kit.h"

static void fs_fit(char *out, size_t cap, int font, const char *word, int room)
{
    snprintf(out, cap, "%s", word ? word : "");
    while (out[0] && ru_width(font, out) > room) out[strlen(out) - 1] = '\0';
}

/* la valeur d'un réglage telle que l'écran l'écrit : sans unité pour les dB et les Hz, le signe devant */
static void fs_value(char out[16], int m, float v)
{
    const char *unit = item_def[m].unit;
    if (!strcmp(unit, "DB")) {
        if (m == M_GATE && v <= -89.5f) { snprintf(out, 16, "OFF"); return; }
        const int t = v < 0.f ? (int)(0.5f - v * 10.f) : (int)(v * 10.f + 0.5f);
        snprintf(out, 16, "%s%d.%d", v < 0.f ? (v < -0.05f ? "-" : "") : (v > 0.05f ? "+" : ""), t / 10, t % 10);
    } else if (!strcmp(unit, "%")) snprintf(out, 16, "%d%%", (int)(v + (v < 0.f ? -0.5f : 0.5f)));
    else if (v < 1000.f) snprintf(out, 16, "%d", (int)(v + 0.5f));
    else { const int t = (int)(v / 100.f + 0.5f); snprintf(out, 16, "%d.%dK", t / 10, t % 10); }
}

/* ce qu'une voie porte : sa lettre, et ce qu'elle a chargé en dernier (préréglage ou favori) */
static void fs_lane_label(const Finisher *s, int lane, char out[12])
{
    static const char *const SHORT[10] = { "FLAT", "GTR", "VOX", "PERC", "WARM", "AIR", "LIVE", "LOOP", "BBOX", "CHOR" };
    const int what = s->lane_what[lane];
    if (what > 99) snprintf(out, 12, "%c F%d", 'A' + lane, what - 99);
    else if (what >= 0 && what <= 9) snprintf(out, 12, "%c %s", 'A' + lane, SHORT[what]);
    else snprintf(out, 12, "%c", 'A' + lane);
}

static void fs_top(RuCanvas *c, const char *a, const char *b, const char *d)
{
    const char *const name[3] = { a, b, d };
    static const int lit[3] = { 1, 0, 0 };
    sk_top(c, name, lit);
}

/* ------------------------------------------------------------ la page TONE --- */

/* sans pieds : la bande du bas dit l'état — le routage, la voie en main (page TONE), MATCH s'il est en service */
static const char *const FS_ROUTE_NAME[N_ROUTE] = { "SPLIT", "CROSS", "MIX", "LINK", "1>BOTH", "SERIES" };
static void fs_status(RuCanvas *c, const Finisher *s, int lane)
{
    char mid[12] = "";
    if (lane >= 0) fs_lane_label(s, lane, mid);
    sk_status(c, FS_ROUTE_NAME[s->route], mid, s->match ? "MATCH" : "", s->match);     /* MATCH : écrit quand il est en service */
}

#define FS_MAGIC_Y  42
static void fs_tone_line(RuCanvas *c, int y, const char *name, const char *value, float frac, int here)
{
    char nm[12], v[20];
    fs_fit(nm, sizeof nm, RU_F5, name, 47);
    fs_fit(v, sizeof v, RU_F5, value, frac >= 0.f ? 36 : 90);
    sk_line(c, y, nm, v, here);
    if (frac >= 0.f) sk_bar(c, SK_BAR_X, y + 1, SK_BAR_W, 7, frac);
}

static void fs_tone(RuCanvas *c, const Finisher *s, int ki)
{
    static const char *const SHORT[N_MIRROR] = { "BASS", "MID", "TREBL", "MAGIC", "COMP", "BRITE", "LOCUT", "WARM",
                                                 "MID F", "ATTCK", "BODYF", "BODY-", "DE-SS", "OUT", "GATE", "CEIL" };
    const int link = s->route == ROUTE_LINK, lane = link ? 0 : ki, row = s->tone_row;
    const int bypass = *s->port[P_BYPASS] > 0.5f;
    char head[16], val[16];
    if (bypass) snprintf(head, sizeof head, "BYPASS");
    else snprintf(head, sizeof head, "%c %d/%d", link ? 'L' : 'A' + lane, row + 1, N_TONE_ROWS);
    fs_top(c, head, row == 0 ? "LANE" : row == 1 ? "PRESET" : row == 2 ? "FAVORITE" : row == ROW_STORE ? "STORE" : item_def[ring_item[row - ROW_ITEMS]].name,
           row == ROW_STORE ? "SAVE" : "MAGIC");

    int first = row - 1; if (first < 0) first = 0; if (first > N_TONE_ROWS - 3) first = N_TONE_ROWS - 3;
    for (int i = 0; i < 3; i++) {
        const int r = first + i, y = SK_ROW_Y + i * SK_ROW_H;
        if (r == 0) {
            if (link) snprintf(val, sizeof val, "A=B"); else snprintf(val, sizeof val, "%c", 'A' + lane);
            fs_tone_line(c, y, "LANE", val, -1.f, r == row);
        } else if (r == 1) {
            fs_tone_line(c, y, "PRSET", presets[s->lane_preset[lane]].name, -1.f, r == row);
        } else if (r == 2) {
            snprintf(val, sizeof val, "%d %s", s->lane_fav[lane] + 1, s->fav_used[s->lane_fav[lane]] ? "OK" : "EMPTY");
            fs_tone_line(c, y, "FAV", val, -1.f, r == row);
        } else if (r == ROW_STORE) {
            if (s->age_s < s->saved_until) snprintf(val, sizeof val, "%d SAVED", s->store_idx + 1);
            else snprintf(val, sizeof val, "TO %d %s", s->store_idx + 1, s->fav_used[s->store_idx] ? "USED" : "EMPTY");
            fs_tone_line(c, y, "STORE", val, -1.f, r == row);
        } else {
            const int m = ring_item[r - ROW_ITEMS]; const float v = s->ch[lane].internal[m];
            fs_value(val, m, v);
            fs_tone_line(c, y, SHORT[m], val, (v - item_def[m].min) / (item_def[m].max - item_def[m].min), r == row);
        }
    }
    for (int x = 0; x < RU_W; x += 2) ru_px(c, x, FS_MAGIC_Y - 1, RU_LIT);
    {
        const float v = s->ch[lane].internal[M_MAGIC];
        fs_value(val, M_MAGIC, v);
        fs_tone_line(c, FS_MAGIC_Y, "MAGIC", val, v / 100.f, 0);
    }
    if (FIN_FEET) sk_bottom(c, "ROUTE", "MATCH", 0, s->match); else fs_status(c, s, lane);
}

/* ----------------------------------------------------------- la page ROUTE --- */

#define FS_ROW_A   15          /* le haut des prises de la voie A ; la voie B est 21 lignes plus bas */
#define FS_ROW_B   36
#define FS_MID(y)  ((y) + 5)   /* la ligne des fils */

/* la jauge d'une prise : 0 à -48 dB et moins, 1 à 0 dB */
static float fs_meter(float peak)
{
    if (peak < 1e-5f) return 0.f;
    const float f = (lin2db_pow(peak * peak) + 48.f) / 48.f;
    return f < 0.f ? 0.f : (f > 1.f ? 1.f : f);
}

/* une prise : son nom dans un cartouche (allumé quand c'est elle que l'encodeur 3 règle), sa jauge à côté */
static void fs_jack(RuCanvas *c, int out, int y, const char *name, int here, float frac, int off)
{
    const int bx = out ? 107 : 0, mx = out ? 102 : 22;
    if (off) {                                   /* une entrée que le routage n'écoute pas : en pointillé, sans jauge */
        ru_dots(c, 0, bx, y, 21); ru_dots(c, 0, bx, y + 10, 21); ru_dots(c, 1, bx, y, 11); ru_dots(c, 1, bx + 20, y, 11);
        ru_text_c(c, RU_F4, bx + 11, y + 3, name, RU_LIT);
        return;
    }
    if (here) { ru_rect(c, bx, y, 21, 11, RU_LIT); ru_text_c(c, RU_F4, bx + 11, y + 3, name, RU_DARK); }
    else { ru_frame(c, bx, y, 21, 11, RU_LIT); ru_text_c(c, RU_F4, bx + 11, y + 3, name, RU_LIT); }
    ru_frame(c, mx, y, 4, 11, RU_LIT);
    int n = frac > 1.f ? 9 : (int)(frac * 9.f);      /* neuf lignes ; il en reste toujours une d'allumée */
    if (n < 1) n = 1;
    ru_rect(c, mx + 1, y + 10 - n, 2, n, RU_LIT);
}

static void fs_arrow(RuCanvas *c, int x, int y)   /* la pointe, en (x, y) */
{
    ru_px(c, x - 2, y - 2, RU_LIT); ru_px(c, x - 1, y - 1, RU_LIT);
    ru_px(c, x - 1, y + 1, RU_LIT); ru_px(c, x - 2, y + 2, RU_LIT);
}

/* un fil : horizontal de x0 à x1 compris */
static void fs_hwire(RuCanvas *c, int x0, int x1, int y) { ru_rect(c, x0, y, x1 - x0 + 1, 1, RU_LIT); }

/* un fil en biais : un point par ligne (ou par colonne), au plus près de la droite */
static void fs_wire(RuCanvas *c, int x0, int y0, int x1, int y1)
{
    const int dx = x1 - x0, dy = y1 - y0, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, n = ax > ay ? ax : ay;
    for (int i = 0; i <= n; i++) {
        const int x = n ? x0 + (2 * ax * i + n) / (2 * n) * (dx < 0 ? -1 : 1) : x0;
        const int y = n ? y0 + (2 * ay * i + n) / (2 * n) * (dy < 0 ? -1 : 1) : y0;
        ru_px(c, x, y, RU_LIT);
    }
}

/* de la jauge d'une entrée à ce qui la reçoit */
static void fs_feed(RuCanvas *c, int y) { fs_hwire(c, 27, 39, y); fs_arrow(c, 39, y); }

/* le rond de la somme, sa croix dedans ; centre (cx, cy) */
static void fs_sum(RuCanvas *c, int cx, int cy)
{
    static const signed char ring[][2] = { {-1,-4},{0,-4},{1,-4}, {-3,-3},{-2,-3},{2,-3},{3,-3}, {-3,-2},{3,-2}, {-4,-1},{4,-1}, {-4,0},{4,0},
                                           {-4,1},{4,1}, {-3,2},{3,2}, {-3,3},{-2,3},{2,3},{3,3}, {-1,4},{0,4},{1,4} };
    for (unsigned i = 0; i < sizeof ring / sizeof ring[0]; i++) ru_px(c, cx + ring[i][0], cy + ring[i][1], RU_LIT);
    ru_rect(c, cx - 2, cy, 5, 1, RU_LIT);
    ru_rect(c, cx, cy - 2, 1, 5, RU_LIT);
}

/* une voie : un cadre épais, ce qu'elle porte au milieu ; en pointillé quand le traitement est hors service */
static void fs_lane(RuCanvas *c, int x, int y, int w, int h, const char *label, int dotted)
{
    if (dotted) { ru_dots(c, 0, x, y, w); ru_dots(c, 0, x, y + h - 1, w); ru_dots(c, 1, x, y, h); ru_dots(c, 1, x + w - 1, y, h); }
    else { ru_frame(c, x, y, w, h, RU_LIT); ru_frame(c, x + 1, y + 1, w - 2, h - 2, RU_LIT); }
    char t[12];
    fs_fit(t, sizeof t, RU_F5, label, w - 6);
    ru_text_c(c, RU_F5, x + w / 2, y + h / 2 - 3, t, RU_LIT);
}

static void fs_route(RuCanvas *c, const Finisher *s)
{
    const char *const *ROUTE = FS_ROUTE_NAME;
    static const char *const JACK[4] = { "IN 1", "IN 2", "OUT 1", "OUT 2" };
    const int r = s->route, j = s->jack, bypass = *s->port[P_BYPASS] > 0.5f;
    const int in2_off = r == ROUTE_BOTH || r == ROUTE_SERIES;
    char lvl[24], la[12], lb[12];
    {
        const float v = j >= 0 ? s->lvl_db[j] : 0.f;
        const int t = v < 0.f ? (int)(0.5f - v * 10.f) : (int)(v * 10.f + 0.5f);
        snprintf(lvl, sizeof lvl, "%s%d.%d DB", v < 0.f ? (v < -0.05f ? "-" : "") : (v > 0.05f ? "+" : ""), t / 10, t % 10);
    }
    if (FIN_FEET) fs_top(c, ROUTE[r], JACK[j], lvl);
    else {                                          /* sans pieds : l'arrêt de l'anneau, et ce que l'encodeur 2 y règle */
        static const char *const STOP[SP_TONE] = { "ROUTE", "IN 1", "IN 2", "OUT 1", "OUT 2", "MATCH" };
        fs_top(c, STOP[s->sub_pos], s->sub_pos == SP_ROUTING ? ROUTE[r] : s->sub_pos == SP_MATCH ? (s->match ? "ON" : "OFF") : lvl, "");
    }
    fs_lane_label(s, 0, la); fs_lane_label(s, 1, lb);

    fs_jack(c, 0, FS_ROW_A, "IN1", j == 0, fs_meter(s->meter[L_IN1]), 0);
    fs_jack(c, 0, FS_ROW_B, "IN2", j == 1, fs_meter(s->meter[L_IN2]), in2_off);
    fs_jack(c, 1, FS_ROW_A, "OUT1", j == 2, fs_meter(s->meter[L_OUT1]), 0);
    fs_jack(c, 1, FS_ROW_B, "OUT2", j == 3, fs_meter(s->meter[L_OUT2]), 0);

    const int ya = FS_MID(FS_ROW_A), yb = FS_MID(FS_ROW_B);
    if (r == ROUTE_SERIES) fs_hwire(c, 27, 30, ya);             /* trop court pour une pointe */
    else fs_feed(c, ya);
    if (in2_off) ru_dots(c, 0, 27, yb, r == ROUTE_SERIES ? 33 : 13);   /* IN 2 n'est pas écoutée */
    else fs_feed(c, yb);

    switch (r) {
    case ROUTE_SPLIT: case ROUTE_CROSS: case ROUTE_MIX:
        fs_lane(c, 40, FS_ROW_A - 1, 40, 13, la, bypass);
        fs_lane(c, 40, FS_ROW_B - 1, 40, 13, lb, bypass);
        if (r == ROUTE_SPLIT) { fs_hwire(c, 80, 100, ya); fs_hwire(c, 80, 100, yb); }
        else if (r == ROUTE_CROSS) {                            /* chaque voie sort par la prise d'en face */
            fs_hwire(c, 80, 86, ya); fs_hwire(c, 80, 86, yb);
            fs_wire(c, 86, ya, 96, yb); fs_wire(c, 86, yb, 96, ya);
            fs_hwire(c, 96, 100, ya); fs_hwire(c, 96, 100, yb);
        } else {                                                /* les deux voies se somment, la somme sort partout */
            fs_hwire(c, 80, 83, ya); fs_hwire(c, 80, 83, yb);
            fs_wire(c, 83, ya, 88, 26); fs_wire(c, 88, 35, 83, yb); ru_px(c, 88, 34, RU_LIT);
            fs_sum(c, 92, 30);
            fs_wire(c, 95, 26, 98, ya); fs_wire(c, 96, 35, 98, yb); ru_px(c, 95, 34, RU_LIT);
            fs_hwire(c, 98, 100, ya); fs_hwire(c, 98, 100, yb);
        }
        break;
    case ROUTE_LINK:                                            /* une seule voie, stéréo : les réglages de A valent pour B */
        fs_lane(c, 40, FS_ROW_A - 1, 40, 34, "", bypass);
        ru_text(c, RU_F5, 53, 26, "A=B", RU_LIT);
        ru_text(c, RU_F4, 49, 38, "STEREO", RU_LIT);
        fs_hwire(c, 80, 100, ya); fs_hwire(c, 80, 100, yb);
        break;
    case ROUTE_BOTH:                                            /* IN 1 seule, traitée par A, sur les deux sorties */
        fs_lane(c, 40, FS_ROW_A - 1, 40, 13, la, bypass);
        fs_lane(c, 40, FS_ROW_B - 1, 40, 13, "", 1);
        fs_hwire(c, 80, 100, ya);
        fs_wire(c, 88, ya, 96, yb);
        fs_hwire(c, 96, 100, yb);
        break;
    default:                                                    /* SERIES : IN 1 traverse A puis B, sur les deux sorties */
        fs_lane(c, 31, FS_ROW_A - 1, 28, 13, "A", bypass);
        fs_lane(c, 66, FS_ROW_A - 1, 28, 13, "B", bypass);
        fs_hwire(c, 59, 65, ya); fs_arrow(c, 65, ya);
        fs_hwire(c, 94, 100, ya);
        ru_rect(c, 97, ya, 1, yb - ya + 1, RU_LIT);
        fs_hwire(c, 97, 100, yb);
        break;
    }
    fs_arrow(c, 100, ya); fs_arrow(c, 100, yb);
    if (FIN_FEET) sk_bottom(c, "TONE", "MATCH", 0, s->match); else fs_status(c, s, -1);
}

/* ------------------------------------------------------------- l'onglet --- */

static void fs_tag(RuCanvas *c, FinScreen *f)
{
    FsTag *g = &f->tag;
    if (__atomic_exchange_n(&g->fresh, 0, __ATOMIC_ACQ_REL)) g->t = FS_NAME_S;
    if (!g->show || !g->name[0]) g->t = 0.0;
    if (g->kept) {
        if (g->stride == FS_STRIDE && g->rows == FS_TAG_H)
            for (int r = 0; r < FS_TAG_H; r++)
                if (!memcmp(f->cur + r * FS_STRIDE, g->over + r * FS_STRIDE, FS_STRIDE))
                    memcpy(f->cur + r * FS_STRIDE, g->under + r * FS_STRIDE, FS_STRIDE);
        g->kept = 0;
    }
    if (!(g->t > 0.0)) return;
    memcpy(g->under, f->cur, FS_TAG_H * FS_STRIDE);
    sk_name_tag(c, g->name);
    memcpy(g->over, f->cur, FS_TAG_H * FS_STRIDE);
    g->kept = 1; g->stride = FS_STRIDE; g->rows = FS_TAG_H;
    g->t -= (double)f->age;
}

static void fs_render(FinScreen *f, const Finisher *s, int ki)
{
    RuCanvas c;
    ru_begin(&c, f->cur, NULL);
    if (s->page == PAGE_ROUTE) fs_route(&c, s); else fs_tone(&c, s, ki);
    fs_tag(&c, f);
}

/* -------------------------------------------------------------- l'envoi --- */

static int fs_band_span(const FinScreen *f, int band, int *c0, int *c1, int *y1)
{
    const int y0 = band * 8;
    int bw = ((int)f->w + 7) / 8;
    *y1 = y0 + 8; *c0 = FS_STRIDE; *c1 = -1;
    if (*y1 > (int)f->h) *y1 = (int)f->h;
    if (bw > FS_STRIDE) bw = FS_STRIDE;
    for (int y = y0; y < *y1; y++)
        for (int c = 0; c < bw; c++)
            if (f->cur[y * FS_STRIDE + c] != f->dev[y * FS_STRIDE + c]) {
                if (c < *c0) *c0 = c;
                if (c > *c1) *c1 = c;
            }
    return *c1 >= 0;
}

/* Les bandes de 8 lignes qui ont changé, réduites aux colonnes d'octets touchées, payées en jetons. Une
   image part entière ou attend : on chiffre d'abord tout ce qui a changé, et si on ne peut pas payer, rien
   ne part - sauf si c'est plus que le seau ne contiendra jamais ; alors elle part par bandes, et la bande
   impayée est celle par où le tour suivant commence. */
static void fs_flush(FinScreen *f, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)f->h + 7) / 8;
    uint8_t buf[8 * FS_STRIDE];
    if (nb > FS_H / 8) nb = FS_H / 8;
    if (!mandatory) {
        float total = 0.f;
        for (int band = 0; band < nb; band++) {
            int c0, c1, y1;
            if (fs_band_span(f, band, &c0, &c1, &y1)) total += (float)((c1 - c0 + 1) * (y1 - band * 8));
        }
        if (f->tokens < total && total <= FS_BUCKET) { f->skipped++; return; }
    }
    for (int i = 0; i < nb; i++) {
        int band = (f->band0 + i) % nb;
        int y0 = band * 8, y1, c0, c1;
        int bw = ((int)f->w + 7) / 8, stride, cost, width;
        if (bw > FS_STRIDE) bw = FS_STRIDE;
        if (!fs_band_span(f, band, &c0, &c1, &y1) && !mandatory) continue;
        if (mandatory) { c0 = 0; c1 = bw - 1; }
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (float)cost > f->tokens) { f->band0 = band; f->skipped++; return; }
        f->tokens -= (float)cost;
        if (f->tokens < 0.f) f->tokens = 0.f;
        for (int y = y0; y < y1; y++) memcpy(buf + (y - y0) * stride, f->cur + y * FS_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)f->w) width = (int)f->w - c0 * 8;
        f->draw->draw_bitmap(f->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0, (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (int y = y0; y < y1; y++) memcpy(f->dev + y * FS_STRIDE + c0, f->cur + y * FS_STRIDE + c0, (size_t)stride);
        f->sends++;
        f->bytes += (uint32_t)cost;
    }
    f->band0 = 0;
}

/* Depuis run(), à chaque bloc. Une poignée nouvelle = un nouvel affichage : tout est à redessiner, et c'est
   ICI qu'on l'apprend, pas dans widget_shown(), pour que l'image et sa copie ne soient touchées que par run(). */
static void fs_tick(FinScreen *f, const Finisher *s, int ki, float dt)
{
    ALABS_HMI_Widget wh;
    if (!f->draw) return;
    wh = __atomic_load_n(&f->handle, __ATOMIC_ACQUIRE);
    if (!wh) { f->last = NULL; return; }
    if (wh != f->last) {
        f->last = wh;
        f->w = f->pw; f->h = f->ph;
        memset(f->dev, 0, FS_BYTES);
        f->virgin = 1;
        f->band0 = 0;
        __atomic_store_n(&f->tag.fresh, 1, __ATOMIC_RELEASE);
    }
    f->age += dt;
    f->tokens += dt * FS_RATE_BPS;
    if (f->tokens > FS_BUCKET) f->tokens = FS_BUCKET;
    f->since += dt;
    if (f->since < FS_PERIOD_S && !f->virgin) return;
    f->since = 0.f;
    fs_render(f, s, ki);
    f->frames++;
    f->age = 0.f;
    fs_flush(f, wh, f->virgin);
    f->virgin = 0;
}

/* Le nom de la page tel que la page web l'a laissé : seize ports, un caractère chacun (capitales ; les
   polices n'ont pas de minuscules). Quand il change l'onglet monte - si pn_show le demande. */
static void fs_name_ports(FinScreen *f, const Finisher *s)
{
    char nm[FS_NAME_N + 1];
    const char *p = nm;
    int n = 0;
    for (; n < FS_NAME_N; n++) {
        int c = (int)(*s->port[P_PN1_0 + n] + 0.5f);
        if (c >= 'a' && c <= 'z') c -= 32;
        else if (c < 32 || c > 95) break;
        nm[n] = (char)c;
    }
    while (n > 0 && nm[n - 1] == ' ') n--;
    nm[n] = 0;
    while (*p == ' ') p++;
    if (strcmp(f->tag.name, p)) {
        memcpy(f->tag.name, p, strlen(p) + 1);
        if (f->tag.name[0]) f->tag.fresh = 1;
    }
    f->tag.show = *s->port[P_PN_SHOW] > 0.5f;
}

/* pas temps réel : la poignée est publiée EN DERNIER */
static void fs_shown(FinScreen *f, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea *area)
{
    uint16_t w = FS_W, h = FS_H;
    if (!wh) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) { w = area->width; h = area->height; }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > FS_W) w = FS_W;
    if (h > FS_H) h = FS_H;
    f->pw = w; f->ph = h;
    __atomic_store_n(&f->handle, wh, __ATOMIC_RELEASE);
}

static void fs_hidden(FinScreen *f, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&f->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&f->handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
}

#endif /* FIN_SCREEN_H */

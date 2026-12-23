/* TRIO ECRAN -- navigation aux cinq commandes generiques (BUILD38).

   On assigne une fois deux switches (sw1, sw2) et trois encodeurs (enc1-3) ;
   toute la navigation est dans le code (choix de Remy, 2026-11-04) :

     switch 1 / switch 2   = exactement le switch gauche / droit
     encodeur 1            = parcourt la liste des reglages
     encodeur 2            = regle la valeur du reglage choisi
     encodeur 3            = le tempo, toujours

   Les encodeurs sont lus AU CRAN (+1 / -1), jamais en valeur absolue. Le
   pas d'un cran vient de info->steps a l'assignation, sinon il s'apprend.
   Pres d'une borne, le port est ramene au milieu par kx : l'encodeur
   devient sans fin, et l'echo du retour au milieu n'est pas pris pour un
   cran.

   Un reglage est toujours un VRAI port du plugin, reecrit par kx : l'interface
   web, les preselections et la pedalboard suivent sans rien de plus.

   Inclus depuis trio.c apres les utilitaires (pv, clampf, snd_of, STYLES,
   GRIDS, KEY_NAME...), avant trio-screen.h qui en dessine la liste. */

#ifndef TRIO_NAV_H
#define TRIO_NAV_H

#define NAV_SHOW_S   3.0    /* l'ecran des reglages reste 3 s apres le dernier cran */
#define NAV_SHADOW_S 0.4    /* le temps qu'arrive l'echo d'une ecriture kx */

enum { NK_INT, NK_PCT, NK_ENUM, NK_BOOL, NK_LIST, NK_SND, NK_SND_PCT, NK_SND_ON, NK_RATIO };

typedef struct {
    const char* name;       /* a l'ecran : 12 signes au plus */
    const char* shortn;     /* sur un encodeur sans ecran : 7 signes */
    int kind;
    int port;               /* port reel, ou decalage dans le bloc du son (NK_SND_*) */
    float mn, mx, step;
} NavItem;

static const NavItem NAV[] = {
    { "TEMPO",       "TEMPO",   NK_INT,     P_TEMPO,       40, 200, 1 },
    { "MODE",        "MODE",    NK_ENUM,    P_MODE,         0,   3, 1 },
    { "STYLE",       "STYLE",   NK_ENUM,    P_STYLE,        0,  23, 1 },
    { "MESURES",     "MESURES", NK_LIST,    P_BARS,         1,   8, 1 },
    { "TEMPS",       "TEMPS",   NK_INT,     P_SIG_NUM,      2,  12, 1 },
    { "UNITE",       "UNITE",   NK_LIST,    P_SIG_DEN,      4,   8, 1 },
    { "METRONOME",   "METRO",   NK_PCT,     P_METRO,        0,   1, 0.05f },
    { "SOUND",       "SOUND",    NK_SND,     -1,             0,  15, 1 },
    { "SON INCLUS",  "INCLUS",  NK_SND_ON,  5,              0,   1, 1 },
    { "SON VOLUME",  "VOLUME",  NK_SND_PCT, 1,              0,   1, 0.05f },
    { "SON HAUTEUR", "HAUTEUR", NK_SND_PCT, 2,            0.5f,  2, 0.05f },
    { "SON DUREE",   "DUREE",   NK_SND_PCT, 3,              0,   1, 0.05f },
    { "SON TIMBRE",  "TIMBRE",  NK_SND_PCT, 4,              0,   1, 0.05f },
    { "SON GAUCHE",  "SON G",   NK_ENUM,    P_SND_L,        0,  15, 1 },
    { "SON DROIT",   "SON D",   NK_ENUM,    P_SND_R,        0,  15, 1 },
    { "FAVORI",      "FAVORI",  NK_INT,     P_FAV_SLOT,     1,   8, 1 },
    { "ACCORDS",     "ACCORDS", NK_BOOL,    P_ACC_ON,       0,   1, 1 },
    { "TONALITE",    "TONALIT", NK_ENUM,    P_KEY,          0,  23, 1 },
    { "GRILLE",      "GRILLE",  NK_ENUM,    P_ACC_STYLE,    0,  17, 1 },
    { "JEU",         "JEU",     NK_ENUM,    P_ACC_VOICING,  0,   7, 1 },
    { "COULEUR",     "COULEUR", NK_ENUM,    P_ACC_COLOR,    0,   3, 1 },
    { "PAR ACCORD",  "PAR ACC", NK_INT,     P_ACC_HOLD,     1,   4, 1 },
    { "SYNCHRO",     "SYNCHRO", NK_ENUM,    P_SYNC,         0,   4, 1 },
    { "PERCU MIDI",  "MIDI",    NK_BOOL,    P_PERC_MIDI,    0,   1, 1 },
    { "MASTER",      "MASTER",  NK_RATIO,   P_MASTER,       0,   2, 0.05f },
};
#define NAV_N ((int)(sizeof(NAV) / sizeof(NAV[0])))

static const char* const NAV_MODES[4] = { "PERCU", "SEQ", "RYTHMES", "FAVORIS" };
static const char* const NAV_VOICE[8] = { "PLAQUE", "ARPEGE", "POMPE", "BASSE-ACC",
                                          "CHARLEST", "BALLADE", "TRAVIS", "VALSE" };
static const char* const NAV_COLOR[4] = { "TRIADE", "7E", "9E", "SUS4" };
static const char* const NAV_SYNC[5]  = { "AUTO", "X1/2", "X1", "X2", "OFF" };

static int nav_port(const Trio* t, int i)
{
    const NavItem* it = &NAV[i];
    if (it->kind == NK_SND_PCT || it->kind == NK_SND_ON) return pad_port(t->nav_snd) + it->port;
    return it->port;
}

/* la valeur courante : celle qu'on vient d'ecrire si l'echo n'est pas encore la */
static float nav_get(const Trio* t, int i)
{
    int p = nav_port(t, i);
    if (NAV[i].kind == NK_SND) return (float)t->nav_snd;
    /* le tempo qui joue est l'interne (tape, ou du looper), pas forcement le port */
    if (p == P_TEMPO && !(t->nav_sh_t > 0.0 && t->nav_sh_port == p))
        return (float)(int)(clampf(t->tempo, 40.0f, 200.0f) + 0.5f);
    if (p < 0) return 0.0f;
    if (t->nav_sh_t > 0.0 && t->nav_sh_port == p) return t->nav_sh_val;
    return pv(t, p);
}

static void nav_value(const Trio* t, int i, char* b)
{
    const NavItem* it = &NAV[i];
    float v = nav_get(t, i);
    int k = (int)(v + (v >= 0 ? 0.5f : -0.5f)), n = 0;
    b[0] = 0;
    switch (it->kind) {
    case NK_INT: case NK_LIST:
        n = put_uint(b, 3, (unsigned)(k < 0 ? 0 : k));
        if (it->port == P_TEMPO) { b[n++] = ' '; b[n++] = 'B'; b[n++] = 'P'; b[n++] = 'M'; }
        b[n] = 0; break;
    case NK_PCT: case NK_SND_PCT: case NK_RATIO:
        n = put_uint(b, 3, (unsigned)(v * 100.0f + 0.5f)); b[n] = 0; break;
    case NK_BOOL:
        put_str(b, &n, v > 0.5f ? "OUI" : "NON", 12); b[n] = 0; break;
    case NK_SND_ON:
        put_str(b, &n, v > 0.5f ? "NON" : "OUI", 12); b[n] = 0; break;   /* le port dit MUET */
    case NK_SND:
        put_str(b, &n, snd_of(t->nav_snd)->name, 12); b[n] = 0; break;
    case NK_ENUM: {
        const char* s = "";
        if (it->port == P_MODE) s = NAV_MODES[k & 3];
        else if (it->port == P_STYLE) s = STYLES[k < 0 ? 0 : k % NSTYLES].name;
        else if (it->port == P_SND_L || it->port == P_SND_R) s = snd_of(k < 0 ? 0 : k % NSND)->name;
        else if (it->port == P_ACC_STYLE) s = GRIDS[k < 0 ? 0 : k % NACC].name;
        else if (it->port == P_ACC_VOICING) s = NAV_VOICE[k & 7];
        else if (it->port == P_ACC_COLOR) s = NAV_COLOR[k & 3];
        else if (it->port == P_SYNC) s = NAV_SYNC[k < 0 ? 0 : (k > 4 ? 4 : k)];
        else if (it->port == P_KEY) {
            int kk = k < 0 ? 0 : k % NKEYS;
            put_str(b, &n, KEY_NAME[kk % 12], 12);
            if (kk >= 12) put_str(b, &n, "M", 12);
            b[n] = 0;
            return;
        }
        put_str(b, &n, s, 12); b[n] = 0;
        break;
    }
    default: break;
    }
}

/* 0..1 pour la barre */
static float nav_frac(const Trio* t, int i)
{
    const NavItem* it = &NAV[i];
    float v = nav_get(t, i), r = it->mx - it->mn;
    if (it->kind == NK_SND_ON) v = 1.0f - v;
    return r > 0.0f ? clampf((v - it->mn) / r, 0.0f, 1.0f) : 0.0f;
}

/* n crans sur le reglage i : on calcule la valeur, on la demande a l'hote */
static void nav_apply(Trio* t, int i, int n)
{
    const NavItem* it = &NAV[i];
    float v = nav_get(t, i), nv;
    int p = nav_port(t, i);
    if (n == 0) return;
    if (it->kind == NK_SND) {
        int s = t->nav_snd + n;
        while (s < 0) s += NSND;
        t->nav_snd = s % NSND;
        return;
    }
    if (p < 0) return;
    if (it->kind == NK_LIST) {
        static const int bars[4] = { 1, 2, 4, 8 }, dens[2] = { 4, 8 };
        const int* L = it->port == P_BARS ? bars : dens;
        int len = it->port == P_BARS ? 4 : 2, j, cur = 0;
        for (j = 0; j < len; j++) if (v + 0.5f >= (float)L[j]) cur = j;
        cur += n;
        if (cur < 0) cur = 0;
        if (cur > len - 1) cur = len - 1;
        nv = (float)L[cur];
    } else if (it->kind == NK_BOOL) {
        nv = n > 0 ? 1.0f : 0.0f;                       /* a droite OUI, a gauche NON */
    } else if (it->kind == NK_SND_ON) {
        nv = n > 0 ? 0.0f : 1.0f;                       /* le port dit MUET : a droite, inclus */
    } else {
        nv = v + (float)n * it->step;
        if (it->kind == NK_INT || it->kind == NK_ENUM) nv = (float)(int)(nv + (nv >= 0 ? 0.5f : -0.5f));
        nv = clampf(nv, it->mn, it->mx);
    }
    if (nv == v) return;
    if (it->port == P_TEMPO && t->sync_src) return;      /* sous horloge, le tempo vient du looper */
    t->nav_sh_port = p; t->nav_sh_val = nv; t->nav_sh_t = NAV_SHADOW_S;
    if (t->kx) t->kx->request_change(t->kx->handle, (uint32_t)p, nv);
}

/* Un encodeur, lu au cran. Renvoie le nombre de crans signes de ce bloc. */
static int nav_detents(Trio* t, int e)
{
    int port = P_ENC1 + e, n;
    float v = pv(t, port), d, a;
    if (t->ctl[port] == &t->neutral) return 0;     /* port absent de cet hote */
    if (!t->enc_init[e]) { t->enc_prev[e] = v; t->enc_init[e] = 1; return 0; }
    if (v == t->enc_prev[e]) return 0;
    if (t->enc_ign[e] > 0.0 && v > 0.4999f && v < 0.5001f) {   /* l'echo du retour au milieu */
        t->enc_prev[e] = v; t->enc_ign[e] = 0.0;
        return 0;
    }
    d = v - t->enc_prev[e];
    t->enc_prev[e] = v;
    a = d < 0.0f ? -d : d;
    if (t->enc_notch[e] <= 0.0f || a < t->enc_notch[e] * 0.75f) t->enc_notch[e] = a;
    n = (int)(a / t->enc_notch[e] + 0.5f);
    if (n < 1) n = 1;
    if (n > 10) n = 10;
    if (t->kx && (v < 0.15f || v > 0.85f)) {             /* sans fin : retour au milieu */
        t->kx->request_change(t->kx->handle, (uint32_t)port, 0.5f);
        t->enc_ign[e] = 0.5;
    }
    return d > 0.0f ? n : -n;
}

/* depuis run(), une fois par bloc */
static void nav_run(Trio* t, double dt)
{
    int n1, n2, n3, e;
    for (e = 0; e < 3; e++) if (t->enc_ign[e] > 0.0) t->enc_ign[e] -= dt;
    if (t->nav_sh_t > 0.0) t->nav_sh_t -= dt;
    if (t->nav_show > 0.0) t->nav_show -= dt;
    n1 = nav_detents(t, 0);
    n2 = nav_detents(t, 1);
    n3 = nav_detents(t, 2);
    if (n1 || n2) {
        if (t->nav_show <= 0.0) t->nav_snd = t->inst_l;   /* on ouvre sur le son du pied */
        t->nav_show = NAV_SHOW_S;
    }
    if (n1) {
        int s = t->nav_sel + n1;
        if (s < 0) s = 0;
        if (s > NAV_N - 1) s = NAV_N - 1;
        t->nav_sel = s;
    }
    if (n2) nav_apply(t, t->nav_sel, n2);
    if (n3) { nav_apply(t, 0, n3); t->tempo_show = 1.0; }    /* NAV[0] = TEMPO */
}

#endif /* TRIO_NAV_H */

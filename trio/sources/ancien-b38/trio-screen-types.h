/* TRIO -- types de l'ecran dessine, inclus AVANT la structure Trio.
   Le code est dans trio-screen.h, inclus apres. */
#ifndef TRIO_SCREEN_TYPES_H
#define TRIO_SCREEN_TYPES_H
#include <stddef.h>
#include <stdint.h>
#include "alabs-hmi-widgets.h"

#define TS_SYMBOL   "screen"
#define TS_W        128
#define TS_H        64
#define TS_STRIDE   (TS_W / 8)
#define TS_BYTES    (TS_H * TS_STRIDE)

#define TS_PERIOD_S   0.040     /* 25 images par seconde au plus */
#define TS_RATE_BPS   6000.0    /* octets de bitmap par seconde, en regime */
#define TS_BUCKET     1100.0    /* une image pleine, un peu plus */
#define TS_FLASH_S    0.15      /* une case de switch s'allume a l'appui */

#define TS_FOOT_Y     50        /* filet du bas */
#define TS_BODY_Y     9
#define TS_BODY_END   48        /* derniere ligne du corps */

typedef struct {
    /* publies par widget_shown() (fil non temps reel), lus par run() :
       la geometrie d'abord, la poignee en dernier, avec une barriere */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;

    /* a run() seul */
    ALABS_HMI_Widget last;               /* la poignee de l'affichage en cours */
    uint16_t w, h;

    const ALABS_HMI_WidgetDraw* draw;    /* fonctionnalite de l'hote, ou NULL */

    uint8_t cur[TS_BYTES];               /* l'image voulue */
    uint8_t dev[TS_BYTES];               /* l'image que l'appareil a */
    int     virgin;                      /* contenu de l'appareil inconnu */
    int     band0;                       /* bande par ou reprendre l'envoi */
    double  since, tokens;
    int     was_visible;                 /* vu par run() au tour precedent */

    int     hl_prev, hr_prev;            /* compteurs d'appuis deja vus */
    double  fl_l, fl_r;                  /* allumage des cases B et C */
    double  clock;                       /* pour les clignotements */

    /* mesures, lues par le banc */
    uint32_t frames, sends, bytes, skipped;
} TrioScreen;

#endif

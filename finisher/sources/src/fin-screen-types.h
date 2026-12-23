/* Finisher -- les types de l'écran dessiné, inclus AVANT la structure Finisher.
   Le code est dans fin-screen.h, inclus après. (Même mécanique que TRIO et Voice.) */
#ifndef FIN_SCREEN_TYPES_H
#define FIN_SCREEN_TYPES_H
#include <stddef.h>
#include <stdint.h>
#include "alabs-hmi-widgets.h"
#include "remy-ui.h"

#define FS_SYMBOL   "screen"
#define FS_W        RU_W
#define FS_H        RU_H
#define FS_STRIDE   RU_STRIDE
#define FS_BYTES    RU_BYTES

#define FS_PERIOD_S   0.050f    /* 20 pictures a second at most */
#define FS_RATE_BPS   6000.0f   /* bitmap bytes a second, sustained */
#define FS_BUCKET     1100.0f   /* one whole picture and a little more */

#define FS_NAME_N     16        /* characters of the page's name */
#define FS_NAME_S     1.0       /* the name stays up this long */
#define FS_TAG_H      12        /* rows the name tab covers */
#define FS_TAG_ROOM   24        /* rows kept for it */

/* The page's name, on a tab over the picture. What the tab covers is kept,
   and what the picture is with the tab on: a row of the picture still equal
   to the row with the tab gets back what was under it. (The picture is
   drawn again whole at every frame, so nothing is ever left to put back;
   build 47 does it all the same and so does this one.) */
typedef struct {
    char    name[FS_NAME_N + 1];
    int     show;                        /* the port pn_show */
    int     fresh;                       /* the page appears, or its name changed */
    double  t;                           /* time the tab still has */
    int     kept, stride, rows;          /* under[] and over[] hold a tab, and its size */
    uint8_t under[FS_TAG_ROOM * FS_STRIDE];
    uint8_t over[FS_TAG_ROOM * FS_STRIDE];
} FsTag;

typedef struct {
    /* published by widget_shown() (not real time), read by run():
       the geometry first, the handle last, with a barrier */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;

    /* run() only */
    ALABS_HMI_Widget last;               /* the handle of the showing in progress */
    uint16_t w, h;

    const ALABS_HMI_WidgetDraw* draw;    /* the host's feature, or NULL */

    uint8_t cur[FS_BYTES];               /* the picture wanted */
    uint8_t dev[FS_BYTES];               /* the picture the device has */
    int     virgin;                      /* device content unknown */
    int     band0;                       /* the band to resume from */
    float   since, tokens;

    /* measures, read by the bench */
    uint32_t frames, sends, bytes, skipped;

    FsTag   tag;
    float   age;                          /* time since the last picture */
} FinScreen;

#endif

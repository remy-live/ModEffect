/* TRIO -- the types of the drawn screen, included BEFORE the Trio structure.
   The code is in trio-screen.h, included after. */
#ifndef TRIO_SCREEN_TYPES_H
#define TRIO_SCREEN_TYPES_H
#include <stddef.h>
#include <stdint.h>
#include "alabs-hmi-widgets.h"
#include "remy-ui.h"

#define TS_SYMBOL   "screen"
#define TS_W        RU_W
#define TS_H        RU_H
#define TS_STRIDE   RU_STRIDE
#define TS_BYTES    RU_BYTES

#define TS_PERIOD_S   0.040     /* 25 pictures a second at most */
#define TS_RATE_BPS   6000.0    /* bitmap bytes a second, sustained */
#define TS_BUCKET     1100.0    /* one whole picture and a little more */
#define TS_FLASH_S    0.15      /* a switch cell lights at the press */

#define TS_NAME_N     16        /* characters of the page's name */
#define TS_NAME_S     1.0       /* the name stays up this long */
#define TS_TAG_H      12        /* rows the name tab covers */
#define TS_TAG_ROOM   24        /* rows kept for it */

/* The page's name, on a tab over the picture. What the tab covers is kept,
   and what the picture is with the tab on: a row of the picture still equal
   to the row with the tab gets back what was under it. (The picture is
   drawn again whole at every frame, so nothing is ever left to put back;
   build 47 does it all the same and so does this one.) */
typedef struct {
    char    name[TS_NAME_N + 1];
    int     show;                        /* the port pn_show */
    int     fresh;                       /* the page appears, or its name changed */
    double  t;                           /* time the tab still has */
    int     kept, stride, rows;          /* under[] and over[] hold a tab, and its size */
    uint8_t under[TS_TAG_ROOM * TS_STRIDE];
    uint8_t over[TS_TAG_ROOM * TS_STRIDE];
} TsTag;

typedef struct {
    /* published by widget_shown() (not real time), read by run():
       the geometry first, the handle last, with a barrier */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;

    /* run() only */
    ALABS_HMI_Widget last;               /* the handle of the showing in progress */
    uint16_t w, h;

    const ALABS_HMI_WidgetDraw* draw;    /* the host's feature, or NULL */

    uint8_t cur[TS_BYTES];               /* the picture wanted */
    uint8_t dev[TS_BYTES];               /* the picture the device has */
    int     virgin;                      /* device content unknown */
    int     band0;                       /* the band to resume from */
    double  since, tokens;
    int     was_visible;

    int     hl_prev, hr_prev;            /* press counts already seen */
    double  fl_l, fl_r;                  /* the cell of each switch, lit */
    double  clock;

    /* measures, read by the bench */
    uint32_t frames, sends, bytes, skipped;

    TsTag   tag;
    double  age;                         /* time since the last picture */

    RuCanvas cv;                         /* the picture being drawn */
} TrioScreen;

#endif

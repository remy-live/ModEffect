/* Stage Whammy -- the types of the drawn screen, included BEFORE the Whammy structure.
   The code is in whammy-screen.h, included after it. (The same mechanics as TRIO, Voice, Finisher.) */
#ifndef WHAMMY_SCREEN_TYPES_H
#define WHAMMY_SCREEN_TYPES_H
#include <stddef.h>
#include <stdint.h>
#include "alabs-hmi-widgets.h"
#include "remy-ui.h"

#define WS_SYMBOL   "whammy"
#define WS_W        RU_W
#define WS_H        RU_H
#define WS_STRIDE   RU_STRIDE
#define WS_BYTES    RU_BYTES

#define WS_PERIOD_S   0.040     /* 25 pictures a second at most */
#define WS_RATE_BPS   6000.0    /* bitmap bytes a second, sustained */
#define WS_BUCKET     1100.0    /* one whole picture and a little more */

#define WS_NAME_N     16        /* characters of the page's name */
#define WS_NAME_S     1.0       /* the name stays up this long */
#define WS_TAG_H      12        /* rows the name tab covers */
#define WS_TAG_ROOM   24        /* rows kept for it */

/* The page's name, on a tab over the picture (see fin-screen-types.h: the same tab). */
typedef struct {
    char    name[WS_NAME_N + 1];
    int     show;                        /* the port pn_show */
    int     fresh;                       /* the page appears, or its name changed */
    double  t;                           /* time the tab still has */
    int     kept, stride, rows;          /* under[] and over[] hold a tab, and its size */
    uint8_t under[WS_TAG_ROOM * WS_STRIDE];
    uint8_t over[WS_TAG_ROOM * WS_STRIDE];
} WsTag;

typedef struct {
    /* published by widget_shown() (not real time), read by run(): the geometry first, the handle last, with a barrier */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;

    /* run() only */
    ALABS_HMI_Widget last;               /* the handle of the showing in progress */
    uint16_t w, h;

    const ALABS_HMI_WidgetDraw* draw;    /* the host's feature, or NULL */

    uint8_t cur[WS_BYTES];               /* the picture wanted */
    uint8_t dev[WS_BYTES];               /* the picture the device has */
    int     virgin;                      /* device content unknown */
    int     band0;                       /* the band to resume from */
    double  since, tokens;

    /* measures, read by the bench */
    uint32_t frames, sends, bytes, skipped;

    WsTag   tag;
    double  age;                         /* time since the last picture */
} WhammyScreen;

#endif

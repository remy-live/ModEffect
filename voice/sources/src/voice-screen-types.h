/* VOICE SCREEN -- the drawn screen, types. Included BEFORE struct Voice;
   the drawing and the sending live in voice-screen.h, included after the
   helpers it reads (param_read, program_label, write_value...).

   Same model as MFX Screen / TRIO ECRAN, which Remy runs on his Dwarf: a
   fullscreen aLabs widget, Mono1 128 x 64, the handle published by
   widget_shown() on the host's thread and picked up by run(). TWO of them
   here, one per page of the pedal: the firmware re-addresses nothing when
   the page changes (page-probe), so a plugin only knows which page is up
   by which widget is shown. */
#ifndef VOICE_SCREEN_TYPES_H
#define VOICE_SCREEN_TYPES_H
#include <stddef.h>
#include <stdint.h>
#include "alabs-hmi-widgets.h"
#include "remy-ui.h"

#define VS_W        128
#define VS_H        64
#define VS_STRIDE   (VS_W / 8)
#define VS_BYTES    (VS_H * VS_STRIDE)

#define VS_PERIOD_S   0.040     /* 25 frames a second at most */
#define VS_RATE_BPS   6000.0    /* bitmap bytes per second, sustained (TRIO's figure) */
#define VS_BUCKET     1100.0    /* one full frame and a little more */
#define VS_ANIM_S     0.080     /* the clock of what blinks: 12.5 steps a second */
#define VS_CALM_S     0.30      /* after NAV has moved: page 1 at the slower pace for this long (left over, see vs_calm) */
#define VS_MOVE_S     0.12      /* ...a new picture at most this often */
#define VS_NAME_N     16        /* characters of a page name */
#define VS_NAME_S     1.0       /* a page name stays up this long */
#define VS_MSG_S      1.5       /* a banner (popup drawn by us) */
#define VS_LIST_S     1.6       /* the program list stays up this long after the last turn */

enum { VS_PAGE_FX = 0, VS_PAGE_SOUND = 1, VS_PAGES = 2 };

typedef struct {
    /* published by widget_shown() (not real time), read by run():
       the geometry first, the handle last, with a barrier */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;

    /* run() only */
    ALABS_HMI_Widget last;
    uint16_t w, h;
    uint8_t cur[VS_BYTES];               /* the picture wanted */
    uint8_t dev[VS_BYTES];               /* the picture the device has */
    int     virgin;                      /* device content unknown: next frame goes whole */
    int     band0;                       /* the band to resume from */
    double  since, tokens, move_since;
    uint32_t frames, sends, bytes, skipped;
    /* the name Remy gave the page on the web, shown on a tab for a moment */
    char    name[VS_NAME_N + 1];
    double  name_t;
} VsPage;

typedef struct {
    const ALABS_HMI_WidgetDraw* draw;    /* the host's feature, or NULL */
    VsPage  page[VS_PAGES];
    int     was_visible;

    double  clock, anim;
    int     tick;                        /* animation step, advances every VS_ANIM_S */

    RuCanvas cv;                         /* the picture being drawn */

    /* page 1: which setting of the pointed effect the list points at,
       per effect, so coming back finds it where it was */
    int     sel[7];
    int     fx_seen;                     /* the effect last drawn */
    double  calm_t;                      /* see vs_calm */

    /* page 2 */
    double  list_t;                      /* the program list is up */

    /* a banner, drawn instead of the firmware's popup */
    char    msg_title[12], msg_body[16];
    double  msg_t;

    /* the clicks of the six encoders: a click sends 0 or 1 and stays
       there, so a CHANGE is a click */
    float   clk_last[6];
    uint8_t clk_have[6];

    int     save_req;                    /* SAVE asked from the feet (SAVE TO, or a named slot of the favourites) */
    /* Which screen the two footswitches of the page serve. The Dwarf's
       footswitches belong to the PAGE, the widgets to a SUB-page: put
       both widgets on one page and the same two switches are under both
       screens. 0 = EFFECTS (nav / validate), 1 = SOUNDS (user / browse).
       Set by run() from which widget the host says is shown. */
    int     route;
    /* SAVE TO: held USER opens a chooser of the six slots; the sound is
       not touched while choosing. save_slot = the slot SAVE writes,
       -1 = the usual rule. */
    int     row2;                        /* page 2: the line encoder 1 points at */
    int     save_mode;
    int     save_pick;
    int     save_slot;
} VoiceScreen;

static inline int vs_page_visible(const VoiceScreen* s, int p)
{
    return s->draw && __atomic_load_n(&s->page[p].handle, __ATOMIC_ACQUIRE) != NULL;
}
static inline int vs_visible(const VoiceScreen* s)
{
    return vs_page_visible(s, VS_PAGE_FX) || vs_page_visible(s, VS_PAGE_SOUND);
}

/* host thread: the handle is published LAST */
static void vs_shown(VoiceScreen* s, int p, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area)
{
    uint16_t w = VS_W, h = VS_H;
    if (!wh || p < 0 || p >= VS_PAGES) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) {
        w = area->width; h = area->height;
    }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > VS_W) w = VS_W;
    if (h > VS_H) h = VS_H;
    s->page[p].pw = w; s->page[p].ph = h;
    __atomic_store_n(&s->page[p].handle, wh, __ATOMIC_RELEASE);
}

static void vs_hidden(VoiceScreen* s, ALABS_HMI_Widget wh)
{
    for (int p = 0; p < VS_PAGES; p++) {
        ALABS_HMI_Widget cur = __atomic_load_n(&s->page[p].handle, __ATOMIC_ACQUIRE);
        if (cur == wh) __atomic_store_n(&s->page[p].handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
    }
}

#endif

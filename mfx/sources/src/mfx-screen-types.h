/* MFX -- the drawn screen, types (BUILD48). Included BEFORE struct Mfx; the
   drawing and the sending live in mfx-screen.h, included after the helpers
   it reads (slot_step, enc_spec, p_format...).

   Same model as TRIO ECRAN (BUILD37), which Remy runs on his Dwarf: one
   fullscreen widget "screen", Mono1 128 x 64, the handle published by
   widget_shown() on the host's thread and picked up by run(). */
#ifndef MFX_SCREEN_TYPES_H
#define MFX_SCREEN_TYPES_H
#include <stddef.h>
#include <stdint.h>
#include "alabs-hmi-widgets.h"
#include "tuner_screen.h"                 /* the tuner slot is TUNER ECRAN's screen (BUILD3) */

#define MS_SYMBOL   "screen"
#define MS_SYMBOL2  "screen2"          /* the fine settings, for the Dwarf's second page */
#define MS_W        128
#define MS_H        64
#define MS_STRIDE   (MS_W / 8)
#define MS_BYTES    (MS_H * MS_STRIDE)

#define MS_PERIOD_S   0.040     /* 25 frames a second at most */
#define MS_RATE_BPS   6000.0    /* bitmap bytes per second, sustained (TRIO's figure) */
#define MS_BUCKET     1100.0    /* one full frame and a little more */
#define MS_ANIM_S     0.080     /* the icons move at 12.5 steps a second */
#define MS_SLIDE_S    0.36      /* an amp slides out, the next slides in */
#define MS_SLIDE_STEP 0.12      /* in three steps: a full-width frame costs 800 bytes */
#define MS_MSG_S      2.0       /* a popup, drawn */
#define MS_PAGE2_S    1.6       /* a page-2 encoder turned: its value, big */
#define MS_MOVE_S     0.12      /* while something moves, a new picture at most this often:
                                   a whole screen is ~1 KB, the link carries 6 KB a second */
#define MS_ZOOM_WAIT  0.50      /* the cursor rests this long, the view zooms in on it */
#define MS_ZOOM_S     0.30
#define MS_SCROLL_S   0.30
#define MS_BACK_S     3.0       /* page 2 stays up this long after the last turn */
#define MS_BACK_MOVE  0.22
enum { NAV_ZOOM = 0, NAV_SCROLL, NAV_DIRECT };

typedef struct {
    /* published by widget_shown() (not real time), read by run():
       the geometry first, the handle last, with a barrier */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;

    /* run() only */
    ALABS_HMI_Widget last;
    uint16_t w, h;
    const ALABS_HMI_WidgetDraw* draw;    /* the host's feature, or NULL */

    uint8_t cur[MS_BYTES];               /* the picture wanted */
    uint8_t dev[MS_BYTES];               /* the picture the device has */
    int     virgin;                      /* device content unknown: next frame goes whole */
    int     band0;                       /* the band to resume from */
    double  since, tokens, clock, anim;
    int     tick;                        /* animation step, advances every MS_ANIM_S */
    int     was_visible;

    int     second;                      /* 0: the pedal ("screen"); 1: its fine settings ("screen2") */

    /* what is drawn is also written down (remy-ui.h): the list being made,
       four header bytes in front, and the last whole one, for the web page */
    RuCanvas cv;
    uint8_t  list[4 + RU_LIST];
    uint8_t  web[4 + RU_LIST];

    /* moving between effects (port screen_nav): zoom out / scroll / direct */
    int     nav_seen;
    double  nav_rest;                    /* time since the cursor last moved */
    float   zoom, cam;                   /* 1 = on the effect, 0 = the whole chain; camera in slots */
    int     zoom_to;
    int     scr_from, scr_dir;
    double  scr_t;                       /* scroll time left */
    double  move_since;

    /* page 2, the back of the pedal */
    float   pg;                          /* 0 = front, 1 = back */
    double  pg_hold;

    /* the amp slide */
    int     amp_seen, amp_prev, slide_dir;
    double  slide_t;                     /* time left, 0 = none */
    double  slide_since;
    int     slide_shown;                 /* the step currently painted */
    float   slide_p;                     /* how far that step is, 0..1 */

    /* a popup, drawn instead of sent while the screen is ours */
    char    msg_title[12], msg_body[16];
    double  msg_t;

    /* the page's name, shown when the page appears or the name changes */
    char    name[17];
    double  name_t;

    /* page 2: the encoders 4-6 have no room on the drawn screen, a banner
       shows the one that just moved */
    float   p2_last[3], p1_last[3];

    /* the tuner: TUNER ECRAN draws it (its needle has mass, so it keeps time) */
    TunerScreen tsc;
    double  tsc_clock;
    int     p2_sel, p2_which;
    double  p2_t;

    /* measures, for the bench */
    uint32_t frames, sends, bytes, skipped;
    double   render_us_max;
} MfxScreen;

static inline int ms_visible(const MfxScreen* s)
{
    return s->draw && __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE) != NULL;
}

/* host thread: the handle is published LAST */
static void ms_shown(MfxScreen* s, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area)
{
    uint16_t w = MS_W, h = MS_H;
    if (!wh) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) {
        w = area->width; h = area->height;
    }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > MS_W) w = MS_W;
    if (h > MS_H) h = MS_H;
    s->pw = w; s->ph = h;
    __atomic_store_n(&s->handle, wh, __ATOMIC_RELEASE);
}

static void ms_hidden(MfxScreen* s, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&s->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&s->handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
}

#endif

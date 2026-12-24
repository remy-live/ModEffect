/* tuner_screen.h - the two drawn screens of TUNER ECRAN (aLabs widgets, Mono1). They read a TunerView
 * snapshot and draw it; they never touch the core.
 *
 * "screen", the whole page, 128 x 64, on the board's kit (stage-kit.h):
 *
 *      SOUND or MUTE |  the look  |  the mode           the three encoders: cut, look, mode
 *      ------------------------------------------
 *      (string by string: the six strings, the one aimed at lit)
 *      the reading, in the look chosen:
 *        ARROWS   the note, chevrons on the side of the error (1 to 3), the cents under it
 *        NEEDLE   the note, the cents beside it, a needle WITH MASS on a -50..+50 scale;
 *                 in tune it parks in the box around the centre tick, the box fills, [A] closes
 *        STROBE   the note, stripes running towards the error, still when right
 *        NUMBERS  the cents, big; the note beside them
 *        NOTE     the note, bigger, one chevron
 *      six strings at once: a dashed line is "in tune", a box and a bar for each string heard
 *      ------------------------------------------
 *         the input   |  HOLD:MODE / HOLD:NEXT          the foot held: what letting go will do, lit
 *
 *      a change is named for a moment in a box over the reading (MUTED, LOOK STROBE, STRING A ...);
 *      the sound cut: MUTE lit, and a wall on each side of the reading
 *
 * "strip", the top of the display only (the Dwarf gives it 124 x 37): the same five looks, placed from
 * the size given; the footswitch line under it stays the firmware's.
 *
 * No version on either: nothing on the Dwarf's screen says which build runs.
 * No libm, no allocation, bounded loops. */
#ifndef TUNER_SCREEN_H
#define TUNER_SCREEN_H

#include <stddef.h>
#include <stdint.h>
#include "alabs-hmi-widgets.h"
#include "tuner_core.h"

#define TSC_SYMBOL   "screen"
#define TSC_STRIP_SYMBOL "strip"   /* top of the display only: the footswitch line stays the firmware's */
#define TSC_W        128
#define TSC_H        64
#define TSC_STRIDE   (TSC_W / 8)
#define TSC_BYTES    (TSC_H * TSC_STRIDE)

#define TSC_PERIOD_S 0.040     /* 25 images per second at most */
#define TSC_RATE_BPS 6000.0    /* bitmap bytes per second, steady state (TRIO) */
#define TSC_BUCKET   1100.0    /* one full image, a bit more */

/* The needle: a critically damped spring (mockup J, chosen 2026-11-04).
   ZETA below 1 gives the small overshoot of mockup K. */
#define TSC_NEEDLE_HZ   2.2
#define TSC_NEEDLE_ZETA 1.0
#define TSC_REST       -50.0    /* where the needle lies when nothing is heard */

typedef struct {
    /* published by widget_shown() (non real-time thread), read by run():
       geometry first, handle last, with a barrier */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;

    /* run() only */
    ALABS_HMI_Widget last;
    uint16_t w, h;
    const ALABS_HMI_WidgetDraw* draw;   /* host feature, or NULL */

    uint8_t cur[TSC_BYTES];             /* the image we want */
    uint8_t dev[TSC_BYTES];             /* the image the device has */
    int     strip;                      /* 1 = the top-only widget, drawn to whatever area it is given */
    int     virgin;
    int     band0;
    double  since, tokens;
    double  nx, nv;                     /* needle: position (cents), speed */
    double  tin;                        /* time spent in tune */
    double  phase;                      /* strobe look: position of the stripes */
    double  px6[6], pv6[6];             /* six-string mode: one damped bar per string */

    /* the page's name, on a tab over the picture for a second (the whole page only) */
    struct {
        char   name[17];
        int    show;                    /* the port pn_show */
        int    fresh;                   /* the page appears, or its name changed */
        double t;                       /* time the tab still has */
    } tag;

    /* measurements, read by the bench */
    uint32_t frames, sends, bytes, skipped;
} TunerScreen;

void tsc_init(TunerScreen* s, const ALABS_HMI_WidgetDraw* draw);
int  tsc_visible(const TunerScreen* s);
void tsc_shown(TunerScreen* s, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area);
void tsc_hidden(TunerScreen* s, ALABS_HMI_Widget wh);

/* From run(), every block, after tuner_run(). */
void tsc_tick(TunerScreen* s, const TunerView* v, double dt);

/* Draws v into s->cur, advancing the strobe by dt. For the bench too. */
void tsc_render(TunerScreen* s, const TunerView* v, double dt);
void tsc_render_strip(TunerScreen* s, const TunerView* v, double dt);   /* uses s->w, s->h */

#endif

/* tuner_screen.h - the drawn screen of TUNER ECRAN (aLabs widget, Starless).
 *
 * One fullscreen widget, 128 x 64, Mono1. It reads a TunerView snapshot and
 * draws it; it never touches the core. Layout validated by Remy on the
 * mockups of 2026-11-04 (G = B + C + D):
 *
 *   y  1-11  string mode: the six strings, the target in inverse video
 *            auto mode:   AUTO | MUTE badge | the input
 *   y 15-42  the note, big, octave and sharp beside it; cents on the side
 *            of the error (left when flat, right when sharp)
 *   y 44-62  a needle WITH MASS on a -50..+50 scale (BUILD2: the strobe
 *            band brought nothing, and every reading jumped). The needle
 *            follows the readings like a damped galvanometer, the number
 *            beside the note follows the needle, at rest it lies at -50
 *   in tune  the needle parks in the box around the centre tick, the box
 *            fills, [A] closes. The background NEVER changes (BUILD3: the
 *            inversion of BUILD2 arrived in bands, Remy saw it happen)
 *   muted    thin frame around the screen
 *
 * The band also carries what the foot will do on release (STRING, MODE,
 * CANCEL) and, for 1.2 s, the change that just happened (SON COUPE...).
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
#define TSC_BUILD_WORDS "TUNER BUILD 7"   /* shown 2 s when the top widget appears: proves which binary runs */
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
    double  intro;                      /* seconds left of the build banner, after each showing */
    double  px6[6], pv6[6];             /* six-string mode: one damped bar per string */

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

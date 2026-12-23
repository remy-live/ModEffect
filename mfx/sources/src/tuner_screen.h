/* tuner_screen.h — the tuner as the board draws it: the body of a page
 * (rows TSC_BODY_Y0 .. TSC_BODY_Y1), on the canvas of the pedal that shows it.
 * The three encoder cells above and the two switch cells below belong to
 * that pedal; so does the moment the notice is laid over them.
 */
#ifndef TUNER_SCREEN_H
#define TUNER_SCREEN_H

#include "remy-ui.h"
#include "tuner_core.h"

#define TSC_BODY_Y0  10
#define TSC_BODY_Y1  51

/* The needle has a mass: natural frequency and damping of the spring that
   pulls it to the pitch. */
#define TSC_NEEDLE_HZ   2.2
#define TSC_NEEDLE_ZETA 1.0
#define TSC_REST       -50.0    /* where the needle lies when nothing is heard */

/* what the drawing remembers from one picture to the next */
typedef struct {
    double nx, nv;              /* the needle: position (cents), speed */
    double tin;                 /* time spent in tune */
} TunerScreen;

void tsc_init(TunerScreen* s);

/* the body: strings, scale, box, note, needle, cents, the mute frame.
   dt = time since the last picture, for the needle. */
void tsc_body(TunerScreen* s, RuCanvas* c, const TunerView* v, double dt);

/* the framed word (a change just made, a switch kept down): over everything,
   so the pedal calls it last */
void tsc_notice(RuCanvas* c, const TunerView* v);

#endif

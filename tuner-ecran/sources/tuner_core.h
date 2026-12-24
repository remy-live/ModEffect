/* tuner_core.h - tuner engine for MOD Dwarf, free of any LV2 dependency.
 *
 * The core talks to the outside world only through TunerUI, so the same code
 * runs under the real HMI on the Dwarf and under the simulated screen of the
 * desktop test bench.
 */
#ifndef TUNER_CORE_H
#define TUNER_CORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Label width imposed by the Dwarf footswitch. */
#define TUNER_LABEL_LEN 7

typedef enum {
    TUNER_LED_OFF = 0,
    TUNER_LED_RED,
    TUNER_LED_GREEN,
    TUNER_LED_BLUE,
    TUNER_LED_YELLOW,
    TUNER_LED_CYAN,
    TUNER_LED_MAGENTA,
    TUNER_LED_WHITE
} TunerLed;

/* The three surfaces the plugin can draw on, one per assignable contact. */
typedef enum {
    TUNER_SURF_MAIN = 0,   /* the main footswitch */
    TUNER_SURF_SOURCE,     /* the input selector contact */
    TUNER_SURF_SEL,        /* the string selector, foot shaped */
    TUNER_SURF_WHEEL,      /* its knob shaped twin: the encoder readout */
    TUNER_SURF_COUNT
} TunerSurface;

/* Display sink. Any callback may be NULL.
 * A footswitch draws a NAME and a VALUE: two lines, not one.
 * An encoder draws a title of 8, a value of 8, a unit of 7, and a bar. */
typedef struct {
    void* ctx;
    void (*set_label)(void* ctx, int surface, const char* label);
    void (*set_value)(void* ctx, int surface, const char* value);
    void (*set_unit)(void* ctx, int surface, const char* unit);
    void (*set_indicator)(void* ctx, int surface, float position);
    void (*set_led)(void* ctx, int surface, TunerLed colour, int on_ms, int off_ms);
    void (*popup)(void* ctx, int surface, const char* title, const char* message);
} TunerUI;

/* Control port values, read once per run() pass. */
typedef struct {
    float step;      /* main footswitch, momentary: >0.5 == pressed */
    float source;    /* contact: advances the input on ANY change */
    float sel;       /* contact: advances the selection on ANY change */
    float wheel;     /* knob shaped twin of sel: ANY change advances too */
    float mute_on;   /* 0 = the switch still marks tuning but the sound passes */
    float ref_a;     /* reference pitch in Hz, e.g. 440 */
    float long_ms;   /* boundary between a short press and a medium press */
    float probe;     /* 0 = tuner, 1 = charset, 2 = label rate, 3 = press time */
    float style;     /* legacy, ignored: superseded by look */
    float look;      /* 0 arrows, 1 needle, 2 strobe, 3 numbers, 4 note only */
    float mode_sel;  /* knob: 0 AUTO, 1 six strings, 2..7 the strings E A D G B E; acts when it CHANGES */
    float cut;       /* knob or switch: 1 cuts the sound, 0 lets it pass; acts when it CHANGES */
} TunerCtl;

typedef struct TunerCore TunerCore;

TunerCore* tuner_new(double sample_rate);
void       tuner_free(TunerCore* t);
void       tuner_set_ui(TunerCore* t, const TunerUI* ui);
void       tuner_activate(TunerCore* t);

/* in1, in2 and out may alias. in2, cents_out and freq_out may be NULL. */
void tuner_run(TunerCore* t, const float* in1, const float* in2, float* out, float* out2,
               uint32_t nframes, const TunerCtl* ctl,
               float* cents_out, float* freq_out);

/* Everything the drawn screen needs, in one snapshot taken after
 * tuner_run(). Pure reading: the screen never touches the core. */
typedef struct {
    int   have_pitch;   /* a note is heard */
    int   in_tune;      /* same hysteretic step as the LED: green */
    float cents;        /* signed, valid if have_pitch */
    float freq;
    int   note_midi;    /* the note being named, 0 if none */
    int   mode_auto;    /* 1 chromatic, 0 string by string */
    int   mode_poly;    /* 1 = six strings at once (BUILD4) */
    int   poly_show;    /* draw the six bars: forced mode, or AUTO heard a strum */
    int   look;         /* 0 arrows, 1 needle, 2 strobe, 3 numbers, 4 note only */
    int   poly_have[6]; /* low E first */
    int   poly_ok[6];
    float poly_cents[6];
    int   target;       /* 0..5, low E first */
    int   muted;
    int   source;       /* 0 in 1, 1 in 2, 2 both */
    int   hint;         /* foot down: 0 nothing to say, 1 string, 2 mode, 3 cancel */
    const char* flash;  /* a change being named right now, NULL if none */
    int   probe;        /* 0 = tuner */
    const char* probe_text;
} TunerView;

void tuner_view(const TunerCore* t, TunerView* v);

/* Introspection, for the test bench only. */
const char* tuner_last_label(const TunerCore* t);   /* main switch, name line */
const char* tuner_last_value(const TunerCore* t);   /* main switch, value line */
int         tuner_source(const TunerCore* t);      /* 0 in 1, 1 in 2, 2 mix */
int         tuner_selection(const TunerCore* t);   /* 0 auto, 1..6 strings */
int         tuner_latching(const TunerCore* t);    /* the switch was assigned latching */
int         tuner_note_midi(const TunerCore* t);   /* the note being named, 0 if none */
int         tuner_is_muted(const TunerCore* t);
int         tuner_mode_is_auto(const TunerCore* t);
int         tuner_target_index(const TunerCore* t);
float       tuner_last_freq(const TunerCore* t);
uint32_t    tuner_label_writes(const TunerCore* t);

#ifdef __cplusplus
}
#endif
#endif

/*
 * MFX — six-effect pedal for the MOD Dwarf (electric guitar, mono).
 *
 * Chain (fixed): FUZZ -> DRIVE -> SOLO -> CHORUS -> TREM -> DELAY.
 * Cycle order for the foot cursor: DRIVE, FUZZ, CHORUS, DELAY, SOLO, TREM.
 *
 * One TEMPO for the whole pedal (the beat, what you tap). The delay time is
 * tempo x delay_div (quarter, dotted eighth, eighth, triplet, sixteenth) and
 * the tremolo pulses trem_div times per beat, so both stay on the same beat
 * whatever the delay's subdivision. Tap tempo: hold NAV while pointing DELAY or
 * TREM to arm; VALIDATE then becomes the tap button (first tap, second tap
 * = tempo); NAV keeps navigating and the arming survives it, so delay and
 * tremolo can be tapped in one session; hold NAV again on either to disarm,
 * or 3 s without a tap.
 *
 * Control model (same rule as Fade): the on/off STATE of each effect lives
 * inside the plugin. Every control port is read as an ORDER, never as the
 * truth.
 *
 * The host does NOT tell us what a source is. Measured on the machine on
 * 2026-09-06: addressed() arrives with caps == 0 and flags == 0, so the
 * Momentary flag is useless and "only write a zone if its capability is
 * declared" would write nothing at all. Two consequences, applied here:
 *   - caps == 0 (or no info) means "everything allowed";
 *   - the foot is recognised by the DURATION of the high state. A momentary
 *     footswitch sends 1 then 0 within a fraction of a second; a web button
 *     (or a footswitch assigned without momentary-on) goes to 1 and STAYS
 *     until the next click. So: act on the rising edge, and on the falling
 *     edge act again only if the high state lasted long enough to have come
 *     from a latched source. A short foot press therefore acts once; a web
 *     click on and a web click off act once each. See gesture_edge().
 *
 * NAV advances one step per press (immediately). VALIDATE toggles whichever
 * effect NAV points at (or taps, while armed). Each effect also has its own
 * ON port for a dedicated switch. DELAY and TREM are the exception on NAV: a
 * press that STARTS while already pointing one of them waits for release
 * (advance) or for `hold` ms (arm/disarm tap tempo). A press that merely
 * ARRIVES there through its own advance never arms — the decision is pinned
 * to sel at the moment of press.
 *
 * SOLO gives body for a lead: a compressor (sustain), a wide mid bump (body)
 * and a level lift, all crossfaded in like the other blocks.
 *
 * Transitions: fuzz/drive/solo/chorus always run; switching one on or off
 * is an equal-power crossfade between block input and block output. The
 * delay is never bypassed: off cuts its input and, if tail > 0, fades the
 * wet out; tail = 0 lets the repeats die. Its real time is internal
 * (delay_time adopted only on a CHANGE) so a tap holds against a stationary
 * web slider; delay_time_out reports the true value.
 *
 * Write-back (EQ10 BUILD2 recipe): a plugin may not write its own input
 * ports, but the kx control-input-port-change-request feature lets it ASK
 * the host, and mod-host implements it. Every value moved by an encoder or a
 * tap is pushed back into its port, so the web knob turns and the value is
 * saved with the pedalboard. shadow[] is what we believe the host holds,
 * pending[] a request in flight, so our own write landing is not mistaken
 * for a hand on the web page. Without the feature the sound still follows,
 * only the host's copy goes stale.
 *
 * Every audible parameter is smoothed (10 ms) so a turning encoder never
 * zips. No libm: exp, log2, tanh, sin, cos, tan are written here.
 */

#define _DEFAULT_SOURCE
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>

#include <lv2/core/lv2.h>
#include "lv2-hmi.h"
#include "control-input-port-change-request.h"   /* kx: write back into our own ports (EQ10 recipe) */
#include "tuner_core.h"
#include "web-mirror.h"                              /* BUILD67: the drawn screen, on the web page */
#include "mc6-feedback.h"                            /* BUILD71: the controller follows the Dwarf */
#include "mfx-screen-types.h"                       /* the drawn screen (aLabs HMI widgets) */
#include <lv2/state/state.h>
#include <lv2/urid/urid.h>
#include <lv2/atom/atom.h>                          /* dwarf-tuner v18, taken whole */
/* octave_block.h is included further down: it uses clampf and f_cos_turn */

/* The two optimisations that measured well are now simply the plugin: on
   Rémy's Dwarf, 1074 us a block became 782 us for one 256-sample block, 27 %
   off, with no difference he could hear. The twin that carried them is gone.
   MFX_FAST_TRK stays available but off — see the note at its definition. */
#define MFX_FAST_TANH   /* measured on the Dwarf: the bulk of the 27 %  */
#define MFX_FAST_CMP    /* the compressor clamps 80 us later, inaudible */
/* Two editions of one source: MFX Screen (electric guitar) and, with
   -DMFX_ACOUSTIC, MFX Acoustic Screen. */
#ifdef MFX_ACOUSTIC
#define MFX_URI "http://remy-live.github.io/lv2/mfx-acoustic-screen"
#else
#define MFX_URI "http://remy-live.github.io/lv2/mfx-screen"
#endif

/* the exact form Rémy's tool greps for, BUILD_TAG=...; the grep in INSTALLER still matches inside */
__attribute__((used)) static const volatile char BUILD_TAG[] =
#ifdef MFX_ACOUSTIC
    "BUILD_TAG=MFXA_BUILD34_AARCH64_20261223";
#else
    "BUILD_TAG=MFX_BUILD79_AARCH64_20261223";
#endif

/* ------------------------------------------------------------------ ports */

enum {
    P_IN = 0,
    P_OUT,
    P_NAV,          /* 2  footswitch: advances, special case on DELAY */
    P_SELECT,       /* 3  encoder 1..5 */
    P_DRIVE_ON,     /* 4 */
    P_FUZZ_ON,      /* 5 */
    P_CHORUS_ON,    /* 6 */
    P_DELAY_ON,     /* 7 */
    P_XFADE,        /* 8  ms */
    P_HOLD,         /* 9  ms — hold on NAV to arm/disarm tap tempo (DELAY only) */
    P_DRIVE,        /* 10 0..1 */
    P_DRIVE_TONE,   /* 11 Hz */
    P_DRIVE_LEVEL,  /* 12 dB */
    P_DRIVE_TYPE,   /* 13 0 CRUNCH / 1 LAMPE */
    P_FUZZ,         /* 14 0..1 */
    P_FUZZ_TONE,    /* 15 Hz */
    P_FUZZ_LEVEL,   /* 16 dB */
    P_CH_RATE,      /* 17 Hz */
    P_CH_DEPTH,     /* 18 0..1 */
    P_CH_MIX,       /* 19 0..1 */
    P_DL_TIME,      /* 20 ms — adopted only on a change */
    P_DL_FB,        /* 21 0..0.95 */
    P_DL_MIX,       /* 22 0..1 */
    P_DL_TAIL,      /* 23 ms, 0 = natural decay */
    P_GATE,         /* 24 dB, -90 = off */
    P_VALIDATE,     /* 25 footswitch: toggles whatever NAV points at */
    P_DL_TIME_OUT,  /* 26 ms, OUTPUT — the real delay time, after taps */
    P_SOLO_ON,      /* 27 */
    P_SOLO_BODY,    /* 28 dB, mid bump */
    P_SOLO_SUSTAIN, /* 29 0..1, compression amount */
    P_SOLO_LEVEL,   /* 30 dB, lift */
    P_TREM_ON,      /* 31 */
    P_TREM_DEPTH,   /* 32 0..1 */
    P_TREM_SHAPE,   /* 33 0 sine .. 1 square */
    P_TREM_DIV,     /* 34 1, 2, 4 — pulses per delay time */
    P_ENC1,         /* 35 virtual encoder 1 (0..1, pickup) */
    P_ENC2,         /* 36 virtual encoder 2 */
    P_ENC3,         /* 37 virtual encoder 3 */
    P_DL_DIV,       /* 38 delay subdivision of the beat */
    P_DL_TONE,      /* 39 Hz, tone of the repeats */
    P_DRIVE_MENU,   /* 40 per-effect preset lists: 0 = MANUEL */
    P_FUZZ_MENU,    /* 41 */
    P_CHORUS_MENU,  /* 42 */
    P_DELAY_MENU,   /* 43 */
    P_SOLO_MENU,    /* 44 */
    P_TREM_MENU,    /* 45 */
    P_DL_WOW,       /* 46 0..1, tape wow & flutter on the repeats */
    P_PAIR_MODE,    /* 47 contact: ANY change opens or closes the two-effect mode */
    P_TUNER_REF,    /* 48 Hz, the tuner's reference A */
    P_OCT_ON,       /* 49 */
    P_OCT_MIX,      /* 50 0..1 */
    P_OCT_TONE,     /* 51 Hz */
    P_OCT_SPLIT,    /* 52 Hz, only what is below gets octaved */
    P_OCT_MENU,     /* 53 */
    P_CPU_OUT,      /* 54 OUTPUT, microseconds spent in run() per block */
    P_CPU_SHOW,     /* 55 put the cost on the three encoders */
    P_AMP_ON,       /* 56 */
    P_AMP_GAIN,     /* 57 0..1 */
    P_AMP_MID,      /* 58 0..1 */
    P_AMP_LEVEL,    /* 59 dB */
    P_AMP_BASS,     /* 60 0..1 */
    P_AMP_TREBLE,   /* 61 0..1 */
    P_AMP_PRESENCE, /* 62 0..1 */
    P_AMP_VOICE,    /* 63 0 Fender / 1 Marshall */
    P_AMP_CAB,      /* 64 0 4x10 / 1 4x12 / 2 off */
    P_AMP_MASTER,   /* 65 0..1, the output stage: gain/master is the whole point */
    P_AMP_BRIGHT,   /* 66 0..1, the bright cap */
    P_ENC4,         /* 67 page 2 of the encoders */
    P_ENC5,         /* 68 */
    P_ENC6,         /* 69 */
    P_AMP_GATE,     /* 70 0 = off, otherwise the amp's own noise gate */
    P_DRIVE_GATE,   /* 71 */
    P_FUZZ_GATE,    /* 72 */
    P_RV_ON,        /* 73 the reverb, with Shiroverb's six controls */
    P_RV_DECAY,     /* 74 */
    P_RV_DAMPING,   /* 75 */
    P_RV_MIX,       /* 76 */
    P_RV_RATIO,     /* 77 0.5 .. 2 */
    P_RV_TONE,      /* 78 */
    P_RV_SHIMMER,   /* 79 */
    P_RV_MENU,      /* 80 the reverb's own sound list */
    P_RV_LEVEL,     /* 81 dB, the reverb's own gain */
    /* 82..90: each slot's place in the chain, one switch each on the web page.
       0 ACTIF, 1 MASQUE (still plays, the cursor skips it), 2 RETIRE (out of
       the chain, costs nothing). The pedal's page 2 writes the same ports,
       so the web and the pedal always agree. */
    P_CH_DRIVE,     /* 82 */
    P_CH_FUZZ,      /* 83 */
    P_CH_CHORUS,    /* 84 */
    P_CH_DELAY,     /* 85 */
    P_CH_SOLO,      /* 86 */
    P_CH_TREM,      /* 87 */
    P_CH_OCT,       /* 88 */
    P_CH_AMP,       /* 89 */
    P_CH_REV,       /* 90 — the three-way lists above are kept for the
                       descriptor's sake but no longer read: a plain switch
                       replaced them (BUILD38) */
    /* 91..99: one switch per slot, IN THE CHAIN (1, the default) or out of it.
       Being masked (still playing, skipped by the cursor) is a pedal-only
       state, set on page 2 and kept with the rest of the state. */
    P_CHON_DRIVE,   /* 91 */
    P_CHON_FUZZ,    /* 92 */
    P_CHON_CHORUS,  /* 93 */
    P_CHON_DELAY,   /* 94 */
    P_CHON_SOLO,    /* 95 */
    P_CHON_TREM,    /* 96 */
    P_CHON_OCT,     /* 97 */
    P_CHON_AMP,     /* 98 */
    P_CHON_REV,     /* 99 */
    /* 100..102: the three gates in dB, -80 (= OFF) to -20. The 0..1 ports
       above (70..72) showed no threshold at all and could not be set by ear;
       they stay in the descriptor, hidden and no longer read. */
    P_DRIVE_GATE_DB, /* 100 */
    P_FUZZ_GATE_DB,  /* 101 */
    P_AMP_GATE_DB,   /* 102 */
    P_SCREEN_NAV,    /* 103 the drawn screen, between effects: 0 zoom out, 1 scroll, 2 direct */
    P_LOOP_CUT,      /* 104 from the looper (CV): high = cut the effects that follow it, low = give them back */
    P_FOLLOW0,       /* 105..113 one per slot (drive..octave, amp, reverb): does it follow the looper's cut? */
    P_FOLLOW_FUZZ,
    P_FOLLOW_CHORUS,
    P_FOLLOW_DELAY,
    P_FOLLOW_SOLO,
    P_FOLLOW_TREM,
    P_FOLLOW_OCTAVE,
    P_FOLLOW_AMP,
    P_FOLLOW_REVERB, /* 113 */
    P_OCT_VOICE,     /* 114 octave voice: 0 natural, 1 vintage, 2 synth */
    P_OCT_PAD,       /* 115 octave pad layer 0..1 */
    P_OCT_VOLUME,    /* 116 octave volume, dB */
    P_TAP,           /* 117 tap tempo footswitch (momentary): delay time and tremolo sync */
    P_PAGE2,         /* 118 page 2 button (under the encoders): ANY change turns the pedal round */
    P_CH_LEVEL,      /* 119 chorus level, dB, while it plays */
    P_DL_LEVEL,      /* 120 delay level, dB, while it plays */
    P_TREM_LEVEL,    /* 121 tremolo level, dB, while it plays */
    P_SCENE,         /* 122 scene recall: 0 none, 1..4 (a change recalls it) */
    P_SCENE_MASK0,   /* 123 scene 1: which are on (bits), stored flag 512 */
    P_SCENE_MASK1,
    P_SCENE_MASK2,
    P_SCENE_MASK3,
    P_SCENE_AMP0,    /* 127 scene 1: the amp */
    P_SCENE_AMP1,
    P_SCENE_AMP2,
    P_SCENE_AMP3,
    P_SCENE_TEMPO0,  /* 131 scene 1: the delay time, ms */
    P_SCENE_TEMPO1,
    P_SCENE_TEMPO2,
    P_SCENE_TEMPO3,  /* 134 */
    P_SCENE_NEXT,    /* 135 BUILD62: short = next saved scene, held = save */
    P_NAV2,          /* 136 BUILD64: Switch 1 again, for the Dwarf's second page */
    P_VALIDATE2,     /* 137 BUILD64: Switch 2 again */
    P_WEB_NAV,       /* 138 BUILD67: the web page's own feet and encoders */
    P_WEB_VALIDATE,
    P_WEB_ENC1,
    P_WEB_ENC2,
    P_WEB_ENC3,
    P_WEB_WATCH,     /* 143 heartbeat of the web page */
    P_SCR0,          /* 144..175 OUTPUT: the drawn screen, for the web page */
    P_SCR_LAST = P_SCR0 + 31,
    P_TUNER_NAV,     /* 176 BUILD68: off = NAV skips the tuner */
    P_MC_MIDI,       /* 177 BUILD71, atom OUTPUT: feedback to a Morningstar controller */
    P_MC_CH,         /* 178 its channel */
    P_MC_DRIVE,      /* 179..187 the preset letter that shows each effect, 0 = none */
    P_MC_FUZZ,
    P_MC_CHORUS,
    P_MC_DELAY,
    P_MC_SOLO,
    P_MC_TREM,
    P_MC_OCTAVE,
    P_MC_AMP,
    P_MC_REVERB,
    P_MC_TEST,       /* 188 any change: say everything again */
    P_MC_DIAG,       /* 189 OUTPUT: messages sent */
    P_PN_SHOW,       /* 190 show the page name when its page appears */
    P_PN1_0,         /* 191..206 the name of screen 1, one character a port */
    P_PN1_LAST = P_PN1_0 + 15,
    P_PN2_0,         /* 207..222 the name of screen 2 */
    P_PN2_LAST = P_PN2_0 + 15,
    N_PORTS
};

/* effects in CYCLE order (what the foot sees) */
/* N_FX effects, plus TUNER: a seventh CURSOR position that is a mode, not an
   effect — it never appears in the state row and has no on/off. */
enum { FX_DRIVE = 0, FX_FUZZ, FX_CHORUS, FX_DELAY, FX_SOLO, FX_TREM, FX_OCTAVE, N_FX };
#define N_SLOT  (N_FX + 3)
#define SLOT_AMP   N_FX
#define AMP_COLOUR LV2_HMI_LED_Colour_Green
#define REV_COLOUR LV2_HMI_LED_Colour_Green
#define TUNER_COLOUR LV2_HMI_LED_Colour_Red      /* red = the sound is cut */
#define TEMPO_COLOUR LV2_HMI_LED_Colour_Blue     /* blue = a choice in progress, here the tempo */
#define SLOT_REVERB (N_FX + 1)
#define SLOT_TUNER  (N_FX + 2)

#ifdef MFX_ACOUSTIC
static const char *const FX_NAME[N_FX] = { "DRIVE", "FUZZ", "CHORUS", "DELAY", "COMP", "TREM", "OCTAVE" };
#define AMP_SLOT_NAME "PREAMP"
#else
static const char *const FX_NAME[N_FX] = { "DRIVE", "FUZZ", "CHORUS", "DELAY", "SOLO", "TREM", "OCTAVE" };
#define AMP_SLOT_NAME "AMP"
#endif
static const char *slot_name(int s)
{
    return s == SLOT_TUNER ? "TUNER" : (s == SLOT_AMP ? AMP_SLOT_NAME
         : (s == SLOT_REVERB ? "REVERB" : FX_NAME[s]));
}
/* BUILD58 and later: one colour says one thing on every pedal of the board.
   Green = this effect plays. (They each had their own colour before.) */
static const LV2_HMI_LED_Colour FX_COLOUR[N_FX] = {
    LV2_HMI_LED_Colour_Green, LV2_HMI_LED_Colour_Green, LV2_HMI_LED_Colour_Green, LV2_HMI_LED_Colour_Green,
    LV2_HMI_LED_Colour_Green, LV2_HMI_LED_Colour_Green, LV2_HMI_LED_Colour_Green
};
static const uint32_t FX_ON_PORT[N_FX] = { P_DRIVE_ON, P_FUZZ_ON, P_CHORUS_ON, P_DELAY_ON, P_SOLO_ON, P_TREM_ON, P_OCT_ON };
static inline bool has_tempo(int fx) { return fx == FX_DELAY || fx == FX_TREM; }

/* displays (HMI surfaces we may be assigned to). delay_time_out and the
   plain parameters have no custom widget: MOD's default numeric display
   handles an unmanaged port on an assigned encoder. */
enum { D_NAV = 0, D_VALIDATE, D_SELECT, D_DRIVE, D_FUZZ, D_CHORUS, D_DELAY, D_SOLO, D_TREM, D_OCTAVE,
       D_ENC1, D_ENC2, D_ENC3, D_ENC4, D_ENC5, D_ENC6, N_DISP };
static const uint32_t DISP_PORT[N_DISP] = {
    P_NAV, P_VALIDATE, P_SELECT, P_DRIVE_ON, P_FUZZ_ON, P_CHORUS_ON, P_DELAY_ON, P_SOLO_ON, P_TREM_ON, P_OCT_ON,
    P_ENC1, P_ENC2, P_ENC3, P_ENC4, P_ENC5, P_ENC6
};
#define N_ENC 3

/* The three virtual encoders: per effect, three parameters. The encoder port
   is 0..1 and is only a REMOTE read in DETENTS, the EQ10 way (BUILD10-12,
   measured on the machine): we count clicks of the knob, never its position,
   so changing effect never makes anything jump and there is nothing to
   catch. The parameter's real value lives in pval[] (fed from the web port on
   change, or moved by `step` per detent). No recentring: the firmware keeps
   the knob where it is, the course simply ends at the stops; a fast turn
   counts five steps per detent so the whole range is a flick away. */
typedef enum { PK_LIN, PK_LOG, PK_DIV, PK_STEP } ParamKind;
typedef struct { uint32_t port; const char *label; float lo, hi; ParamKind kind; const char *unit; int decimals; float step; bool accel; } ParamSpec;
/* the amp voicings and cabinets are named here, the block itself comes later */
enum { AMP_FENDER = 0, AMP_MARSHALL, AMP_TWEED, AMP_AC30, AMP_JAZZ, AMP_RECTO,
       AMP_DELUXE, AMP_BASSMAN, AMP_HIWATT, AMP_ORANGE,
       AMP_STUDIO, AMP_JC, AMP_CHAUD,           /* three ideas of clean */
       AMP_PIEZO, AMP_ANTILARS, AMP_CORPS,      /* three for an amplified acoustic */
       AMP_SUPER, AMP_TWIN,                     /* fitted on Rémy's NAM captures */
       /* the softer twins, appended so saved indices never move */
       AMP_FENDER_S, AMP_MARSHALL_S, AMP_TWEED_S, AMP_AC30_S, AMP_JAZZ_S, AMP_RECTO_S,
       AMP_DELUXE_S, AMP_BASSMAN_S, AMP_HIWATT_S, AMP_ORANGE_S, AMP_STUDIO_S, AMP_JC_S,
       AMP_CHAUD_S, AMP_SUPER_S, AMP_TWIN_S,
       AMP_N };
enum { CAB_410 = 0, CAB_412, CAB_112, CAB_212, CAB_OFF, CAB_N };

/* the AMP slot's own triple: MID is the control that changes an amp's
   character most, and it is exactly what separates the two voicings */
#ifdef MFX_ACOUSTIC
/* the acoustic treatments: gain is how deep, mid where, master how loud */
static const ParamSpec AMP_PARAM[N_ENC] = {
    {P_AMP_GAIN,   "DEPTH",  0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_MID,    "FREQ",   0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_MASTER, "LEVEL",  0, 1, PK_LIN, "", 2, 0.01f, true},
};
#else
static const ParamSpec AMP_PARAM[N_ENC] = {       /* page 1: the three that make the sound */
    {P_AMP_GAIN,   "GAIN",   0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_MASTER, "MASTER", 0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_MID,    "MID",    0, 1, PK_LIN, "", 2, 0.01f, true},
};
#endif
/* Page 2 is not three more knobs: encoder 4 picks a setting, encoder 5 sets
   it. That way an effect can carry any number of extra settings without
   needing an encoder each — the EQ10 pattern, which Rémy already judged. */
/* Wherever a value has a name, the name is what shows — never the number.
   Seven characters is the ceiling, so the long ones are shortened here and
   nowhere else, so they can be corrected in one place. */
typedef struct { uint32_t port; const char *const *names; int n; } NameTable;
static const char *const N_DRIVE_TYPE[] = { "CRUNCH", "TUBE" };
static const char *const N_DL_DIV_[]    = { "1/4", "1/8 D", "1/8", "1/8 T", "1/16" };
static const char *const N_TREM_DIV[]   = { "", "1/BEAT", "2/BEAT", "", "4/BEAT" };
static const char *const N_CAB[]        = { "4X10", "4X12", "1X12", "2X12", "OFF" };
static const char *const N_MENU_DRIVE[] = { "MANUAL", "CRUNCH", "BLUES", "TUBE", "ROCK", "CLEAN" };
static const char *const N_MENU_FUZZ[]  = { "MANUAL", "VINTAGE", "WALL", "VELCRO", "SOFT" };
static const char *const N_MENU_CHOR[]  = { "MANUAL", "DOUBLE", "80S", "THICK", "LIGHT" };
static const char *const N_MENU_DLY[]   = { "MANUAL", "SLAP", "EIGHTH", "DOTTED", "AMBIENT", "TAPE" };
static const char *const N_MENU_SOLO[]  = { "MANUAL", "SING", "BOOST", "BODY", "COMP" };
static const char *const N_MENU_TREM[]  = { "MANUAL", "SLOW", "SQUARE", "CHOP", "VIBRATO" };
static const char *const N_MENU_OCT[]   = { "MANUAL", "DOUBLED", "ONLY", "DRUM", "SUB" };
static const char *const N_OCT_VOICE[]  = { "NATURAL", "VINTAGE", "SYNTH", "SPLICE" };
static const char *const N_MENU_REV[] = { "MANUAL", "ROOM", "HALL", "PLATE",
                                          "AMBIENT", "CATHEDR", "PAD" };
static const char *const N_AMP_[]       = { "FENDER","MARSHALL","TWEED","AC30","JAZZ","RECTO",
                                            "DELUXE","BASSMAN","HIWATT","ORANGE",
                                            "STUDIO","JC","WARM","PIEZO","ANTIFB","BODY",
                                            "SUPER","TWIN",
                                            "FENDER-","MARSHAL-","TWEED-","AC30-","JAZZ-","RECTO-",
                                            "DELUXE-","BASSMAN-","HIWATT-","ORANGE-","STUDIO-","JC-",
                                            "WARM-","SUPER-","TWIN-" };
#define NT(p,a) { p, a, (int)(sizeof(a)/sizeof(a[0])) }
static const NameTable NAMES[] = {
    NT(P_DRIVE_TYPE, N_DRIVE_TYPE), NT(P_DL_DIV, N_DL_DIV_), NT(P_TREM_DIV, N_TREM_DIV),
    NT(P_AMP_CAB, N_CAB), NT(P_AMP_VOICE, N_AMP_),
    NT(P_DRIVE_MENU, N_MENU_DRIVE), NT(P_FUZZ_MENU, N_MENU_FUZZ), NT(P_CHORUS_MENU, N_MENU_CHOR),
    NT(P_DELAY_MENU, N_MENU_DLY), NT(P_SOLO_MENU, N_MENU_SOLO), NT(P_TREM_MENU, N_MENU_TREM),
    NT(P_OCT_MENU, N_MENU_OCT), NT(P_RV_MENU, N_MENU_REV), NT(P_OCT_VOICE, N_OCT_VOICE),
};
static const char *value_name(uint32_t port, float v)
{
    if ((port == P_DRIVE_GATE_DB || port == P_FUZZ_GATE_DB || port == P_AMP_GATE_DB) && v <= -79.5f)
        return "OFF";
    for (unsigned i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]); ++i) {
        if (NAMES[i].port != port) continue;
        int k = (int)(v + 0.5f);
        if (k < 0) k = 0;
        if (k >= NAMES[i].n) k = NAMES[i].n - 1;
        return NAMES[i].names[k];
    }
    return NULL;
}

#define EXTRA_MAX 8
#define N_SCENE 4
#define SCENE_NAME_N 8                   /* letters of a scene's name */
enum { SCN_AT_OK = SCENE_NAME_N, SCN_AT_CANCEL };   /* cursor past the last letter: the two boxes */
#define HUB_N (N_FX + 2 + N_SCENE)       /* the tuner's list: the nine, then the four scenes */
#ifdef MFX_ACOUSTIC
static const ParamSpec AMP_EXTRA[EXTRA_MAX] = {
    {P_AMP_VOICE,    "MODEL",  0, 32, PK_STEP, "", 0, 1.0f, false},
    {P_AMP_GATE_DB,  "GATE",   -80, -20, PK_LIN, "DB", 0, 1.0f, true},
};
#else
static const ParamSpec AMP_EXTRA[EXTRA_MAX] = {
    {P_AMP_VOICE,    "AMP",    0, 32, PK_STEP, "", 0, 1.0f, false},
    {P_AMP_BASS,     "BASS",     0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_TREBLE,   "TREBLE",   0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_LEVEL,    "LEVEL",  -24, 12, PK_LIN, "DB", 1, 0.5f, true},
    {P_AMP_PRESENCE, "PRESENCE", 0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_BRIGHT,   "BRIGHT", 0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_AMP_GATE_DB,  "GATE",   -80, -20, PK_LIN, "DB", 0, 1.0f, true},
    {P_AMP_CAB,      "CAB",   0, 4, PK_STEP, "", 0, 1.0f, false},
};
#endif
static const ParamSpec REV_EXTRA[EXTRA_MAX] = {
    {P_RV_MENU,    "SOUND",     0, 6, PK_STEP, "", 0, 1.0f, false},
    {P_RV_TONE,    "TONE",    0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_RV_DAMPING, "DAMPING", 0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_RV_SHIMMER, "SHIMMER", 0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_RV_RATIO,   "RATIO",   0.5f, 2, PK_LIN, "", 2, 0.01f, true},
};
/* The reverb's sound list. It sets decay, damping, mix and tone, never the
   shimmer: a preset must not bring back the octave behind your back. */
static const float REV_PRESET[7][4] = {
    /*            decay damping mix   tone */
    /* MANUEL */ {0,    0,      0,    0   },
    /* PIECE  */ {0.20f, 0.55f, 0.22f, 0.45f},
    /* SALLE  */ {0.55f, 0.40f, 0.28f, 0.55f},
    /* PLAQUE */ {0.50f, 0.15f, 0.30f, 0.80f},
    /* AMBIENT*/ {0.70f, 0.45f, 0.40f, 0.50f},
    /* CATHEDR*/ {0.90f, 0.35f, 0.38f, 0.60f},
    /* NAPPE  */ {0.95f, 0.65f, 0.55f, 0.35f},
};
static const ParamSpec FX_EXTRA[N_FX][EXTRA_MAX] = {
    /* DRIVE  */ { {P_DRIVE_MENU, "SOUND",  0, 5, PK_STEP, "", 0, 1.0f, false},
                   {P_DRIVE_TYPE, "TYPE", 0, 1, PK_STEP, "", 0, 1.0f, false},
                   {P_DRIVE_GATE_DB, "GATE", -80, -20, PK_LIN, "DB", 0, 1.0f, true},
                   {0,NULL,0,0,0,NULL,0,0,0} },
    /* FUZZ   */ { {P_FUZZ_MENU,  "SOUND",  0, 4, PK_STEP, "", 0, 1.0f, false},
                   {P_FUZZ_GATE_DB, "GATE", -80, -20, PK_LIN, "DB", 0, 1.0f, true},
                   {0,NULL,0,0,0,NULL,0,0,0} },
    /* CHORUS */ { {P_CHORUS_MENU, "SOUND", 0, 4, PK_STEP, "", 0, 1.0f, false},
                   {P_CH_LEVEL, "LEVEL", -12, 12, PK_LIN, "DB", 1, 0.5f, true},
                   {0,NULL,0,0,0,NULL,0,0,0} },
    /* DELAY  */ { {P_DELAY_MENU, "SOUND", 0, 5, PK_STEP, "", 0, 1.0f, false},
                   {P_DL_TAIL, "TAIL", 0, 5000, PK_LIN, "MS", 0, 50.0f, true},
                   {P_DL_TONE, "TONE", 800, 12000, PK_LOG, "HZ", 0, 0.02f, true},
                   {P_DL_WOW,  "WOW",  0, 1, PK_LIN, "", 2, 0.01f, true},
                   {P_DL_TIME, "TEMPO", 20, 2000, PK_LIN, "MS", 0, 5.0f, true},
                   {P_DL_LEVEL, "LEVEL", -12, 12, PK_LIN, "DB", 1, 0.5f, true},
                   {0,NULL,0,0,0,NULL,0,0,0} },
    /* SOLO   */ { {P_SOLO_MENU, "SOUND", 0, 4, PK_STEP, "", 0, 1.0f, false}, {0,NULL,0,0,0,NULL,0,0,0} },
    /* TREM   */ { {P_TREM_MENU, "SOUND", 0, 4, PK_STEP, "", 0, 1.0f, false}, {P_TREM_LEVEL, "LEVEL", -12, 12, PK_LIN, "DB", 1, 0.5f, true}, {0,NULL,0,0,0,NULL,0,0,0} },
    /* OCTAVE */ { {P_OCT_MENU,  "SOUND", 0, 4, PK_STEP, "", 0, 1.0f, false}, {P_OCT_VOICE, "VOICE", 0, 3, PK_STEP, "", 0, 1.0f, false}, {P_OCT_PAD, "PAD", 0, 1, PK_LIN, "", 2, 0.02f, true}, {P_OCT_VOLUME, "VOLUME", -30, 12, PK_LIN, "DB", 1, 0.5f, true}, {0,NULL,0,0,0,NULL,0,0,0} },
};
typedef struct Mfx Mfx;
static bool slot_visible(const Mfx *m, int s);
static int slot_step(const Mfx *m, int from, int dir);
static bool slot_live(const Mfx *m, int s);
static void chain_derive(Mfx *m);
static int extra_count(const Mfx *m);
static const ParamSpec *extra_at(const Mfx *m, int i);
static const ParamSpec REV_PARAM[N_ENC] = {
    {P_RV_DECAY,   "DECAY",   0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_RV_MIX,     "MIX",     0, 1, PK_LIN, "", 2, 0.01f, true},
    {P_RV_LEVEL,   "LEVEL",  -24, 12, PK_LIN, "DB", 1, 0.5f, true},
};

/* the six ports an amp owns, in the order they are stored per amp */
#define AMP_SET_N 7
static const uint32_t AMP_SET_PORT[AMP_SET_N] = { P_AMP_GAIN, P_AMP_MASTER, P_AMP_MID,
                                                  P_AMP_BASS, P_AMP_TREBLE, P_AMP_LEVEL,
                                                  P_AMP_GATE_DB };
/* The order the amps are met in, at the foot and on the encoder. Indices stay
   where they were saved; only the walk changes. */
#ifdef MFX_ACOUSTIC
static const int AMP_ORDER[] = { AMP_PIEZO, AMP_ANTILARS, AMP_CORPS };
#else
static const int AMP_ORDER[] = {
    AMP_FENDER, AMP_FENDER_S, AMP_MARSHALL, AMP_MARSHALL_S, AMP_TWEED, AMP_TWEED_S,
    AMP_AC30, AMP_AC30_S, AMP_JAZZ, AMP_JAZZ_S, AMP_RECTO, AMP_RECTO_S,
    AMP_DELUXE, AMP_DELUXE_S, AMP_BASSMAN, AMP_BASSMAN_S, AMP_HIWATT, AMP_HIWATT_S,
    AMP_ORANGE, AMP_ORANGE_S, AMP_STUDIO, AMP_STUDIO_S, AMP_JC, AMP_JC_S,
    AMP_CHAUD, AMP_CHAUD_S, AMP_SUPER, AMP_SUPER_S, AMP_TWIN, AMP_TWIN_S,
    AMP_PIEZO, AMP_ANTILARS, AMP_CORPS,
};
#endif
#define AMP_ORDER_N ((int)(sizeof(AMP_ORDER) / sizeof(AMP_ORDER[0])))
static bool amp_allowed(int v)
{
    for (int k = 0; k < AMP_ORDER_N; ++k) if (AMP_ORDER[k] == v) return true;
    return false;
}
static int amp_walk(int cur, int dir)
{
    int k = 0;
    while (k < AMP_ORDER_N && AMP_ORDER[k] != cur) ++k;
    if (k == AMP_ORDER_N) k = 0;
    return AMP_ORDER[(k + dir + AMP_ORDER_N) % AMP_ORDER_N];
}

static const float AMP_SET_DEFAULT[AMP_N][AMP_SET_N] = {
    /*            gain  master  mid   bass  treble  level */
    /* FENDER  */ {0.30f, 0.75f, 0.45f, 0.55f, 0.60f, 0.0f, -80.0f},
    /* MARSHALL*/ {0.40f, 0.70f, 0.60f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* TWEED   */ {0.55f, 0.80f, 0.65f, 0.55f, 0.50f, 0.0f, -64.0f},
    /* AC30    */ {0.30f, 0.10f, 0.50f, 0.50f, 0.65f, 0.0f, -80.0f},
    /* JAZZ    */ {0.15f, 0.60f, 0.55f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* RECTO   */ {0.70f, 0.60f, 0.30f, 0.60f, 0.55f, 0.0f, -52.0f},
    /* DELUXE  */ {0.05f, 0.10f, 0.45f, 0.55f, 0.60f, 0.0f, -80.0f},
    /* BASSMAN */ {0.50f, 0.80f, 0.60f, 0.55f, 0.55f, 0.0f, -64.0f},
    /* HIWATT  */ {0.20f, 0.85f, 0.55f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* ORANGE  */ {0.55f, 0.65f, 0.70f, 0.55f, 0.45f, 0.0f, -58.0f},
    /* STUDIO  */ {0.25f, 0.70f, 0.50f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* JC      */ {0.40f, 0.10f, 0.50f, 0.50f, 0.60f, 0.0f, -80.0f},
    /* CHAUD   */ {0.15f, 0.70f, 0.55f, 0.55f, 0.40f, 0.0f, -80.0f},
    /* the acoustic three: gain = how much treatment, mid = the frequency */
    /* PIEZO   */ {0.55f, 0.70f, 0.50f, 0.45f, 0.50f, 0.0f, -80.0f},
    /* ANTILARS*/ {0.60f, 0.70f, 0.50f, 0.70f, 0.50f, 0.0f, -80.0f},
    /* CORPS   */ {0.50f, 0.70f, 0.50f, 0.50f, 0.50f, 0.0f, -80.0f},
    /* SUPER   */ {0.30f, 0.30f, 0.50f, 0.50f, 0.50f, 0.0f, -80.0f},   /* fitted on the capture */
    /* TWIN    */ {0.00f, 0.60f, 0.50f, 0.50f, 0.50f, 0.0f, -80.0f},
    /* FENDER- */ {0.30f, 0.75f, 0.45f, 0.55f, 0.60f, 0.0f, -80.0f},
    /* MARSHALL-*/ {0.40f, 0.70f, 0.60f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* TWEED-  */ {0.55f, 0.80f, 0.65f, 0.55f, 0.50f, 0.0f, -64.0f},
    /* AC30-   */ {0.30f, 0.10f, 0.50f, 0.50f, 0.65f, 0.0f, -80.0f},
    /* JAZZ-   */ {0.15f, 0.60f, 0.55f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* RECTO-  */ {0.70f, 0.60f, 0.30f, 0.60f, 0.55f, 0.0f, -52.0f},
    /* DELUXE- */ {0.05f, 0.10f, 0.45f, 0.55f, 0.60f, 0.0f, -80.0f},
    /* BASSMAN-*/ {0.50f, 0.80f, 0.60f, 0.55f, 0.55f, 0.0f, -64.0f},
    /* HIWATT- */ {0.20f, 0.85f, 0.55f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* ORANGE- */ {0.55f, 0.65f, 0.70f, 0.55f, 0.45f, 0.0f, -58.0f},
    /* STUDIO- */ {0.25f, 0.70f, 0.50f, 0.50f, 0.55f, 0.0f, -80.0f},
    /* JC-     */ {0.40f, 0.10f, 0.50f, 0.50f, 0.60f, 0.0f, -80.0f},
    /* CHAUD-  */ {0.15f, 0.70f, 0.55f, 0.55f, 0.40f, 0.0f, -80.0f},
    /* SUPER-  */ {0.30f, 0.30f, 0.50f, 0.50f, 0.50f, 0.0f, -80.0f},
    /* TWIN-   */ {0.00f, 0.60f, 0.50f, 0.50f, 0.50f, 0.0f, -80.0f},
};

static const uint32_t FX_MENU_PORT[N_FX] = { P_DRIVE_MENU, P_FUZZ_MENU, P_CHORUS_MENU, P_DELAY_MENU, P_SOLO_MENU, P_TREM_MENU, P_OCT_MENU };
static const ParamSpec FX_PARAM[N_FX][N_ENC] = {
    /* DRIVE  */ { {P_DRIVE,       "DRIVE",   0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_DRIVE_TONE, "TONE",  1500, 8000, PK_LOG, "HZ", 0, 0.02f, true}, {P_DRIVE_LEVEL, "LEVEL", -24, 12, PK_LIN, "DB", 1, 0.5f, true} },
    /* FUZZ   */ { {P_FUZZ,        "FUZZ",    0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_FUZZ_TONE,  "TONE",  1500, 8000, PK_LOG, "HZ", 0, 0.02f, true}, {P_FUZZ_LEVEL,  "LEVEL", -24, 12, PK_LIN, "DB", 1, 0.5f, true} },
    /* CHORUS */ { {P_CH_RATE,     "RATE",    0.05f,8,    PK_LOG, "HZ", 2, 0.03f, true}, {P_CH_DEPTH,   "DEPTH", 0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_CH_MIX,      "MIX",   0,   1,  PK_LIN, "",   2, 0.01f, true} },
    /* DELAY  */ { {P_DL_FB,       "FEEDBACK",0,    0.95f,PK_LIN, "",   2, 0.01f, true}, {P_DL_MIX,     "MIX",   0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_DL_DIV,      "DIV",   0,   4,  PK_STEP, "", 0, 1.0f, false} },
    /* SOLO   */ { {P_SOLO_SUSTAIN,"SUSTAIN", 0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_SOLO_BODY,  "BODY",  0,    12,   PK_LIN, "DB", 1, 0.5f, true}, {P_SOLO_LEVEL,  "LEVEL", 0,   12, PK_LIN, "DB", 1, 0.5f, true} },
    /* TREM   */ { {P_TREM_DEPTH,  "DEPTH",   0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_TREM_SHAPE, "SHAPE", 0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_TREM_DIV,    "DIV",   1,   4,  PK_DIV, "PERBEAT", 0, 1.0f, false} },
    /* OCTAVE */ { {P_OCT_MIX,     "MIX",     0,    1,    PK_LIN, "",   2, 0.01f, true}, {P_OCT_TONE,   "TONE",  300, 12000, PK_LOG, "HZ", 0, 0.02f, true}, {P_OCT_SPLIT,   "SPLIT", 100, 12000, PK_LOG, "HZ", 0, 0.02f, true} },
};

/* the delay's subdivision of the beat: index -> name and factor */
#define N_DL_DIV 5
static const char *const DL_DIV_NAME[N_DL_DIV] = { "1/4", "1/8 D", "1/8", "1/8 T", "1/16" };
static const float       DL_DIV_MUL [N_DL_DIV] = { 1.0f,  0.75f,   0.5f,  0.3333f, 0.25f };

/* ------------------------------------------------------- per-effect menus */
/* Each effect has its own list. Position 0 is MANUEL and sets nothing; any
   other entry pushes that effect's three encoder parameters (and nothing
   else — never the on/off, which belongs to the foot). Touching a knob by
   hand sends the menu back to MANUEL, so it never claims a preset that is no
   longer true. The host owns LV2 presets, so these live in the binary. */
typedef struct { const char *name; float v[N_ENC]; } Prst;
static const Prst FX_PRESET[N_FX][6] = {
  /* DRIVE: drive, tone(Hz), level(dB) */
  { {"MANUAL",{0,0,0}}, {"LIGHT CRUNCH",{0.30f,5200,0}}, {"BLUES",{0.45f,4200,1}},
    {"PUSHED TUBE",{0.70f,4800,0}}, {"ROCK",{0.85f,5600,0}}, {"ALMOST CLEAN",{0.12f,6500,1}} },
  /* FUZZ: fuzz, tone(Hz), level(dB) */
  { {"MANUAL",{0,0,0}}, {"WOOLLY VINTAGE",{0.55f,3200,0}}, {"WALL",{1.00f,4500,0}},
    {"VELCRO",{0.85f,6500,-1}}, {"SOFT FUZZ",{0.35f,3800,1}}, {NULL,{0,0,0}} },
  /* CHORUS: rate(Hz), depth, mix */
  { {"MANUAL",{0,0,0}}, {"SUBTLE DOUBLING",{0.25f,0.30f,0.35f}}, {"80S CHORUS",{1.20f,0.60f,0.55f}},
    {"THICK",{0.45f,0.85f,0.70f}}, {"GENTLE MOVEMENT",{0.70f,0.25f,0.30f}}, {NULL,{0,0,0}} },
  /* DELAY: feedback, mix, div(index) */
  { {"MANUAL",{0,0,0}}, {"SLAPBACK",{0.15f,0.35f,4}}, {"RHYTHMIC EIGHTH",{0.35f,0.40f,2}},
    {"DOTTED EIGHTH",{0.40f,0.45f,1}}, {"AMBIENT LONG",{0.75f,0.50f,0}}, {"DARK TAPE ECHO",{0.55f,0.45f,2}} },
  /* SOLO: sustain, body(dB), level(dB) */
  { {"MANUAL",{0,0,0}}, {"SUSTAINED LEAD",{0.70f,6,5}}, {"CLEAN BOOST",{0.10f,1,6}},
    {"BIG BODY",{0.55f,10,4}}, {"HEAVY COMPRESSION",{1.00f,4,3}}, {NULL,{0,0,0}} },
  /* TREM: depth, shape, div(pulses per beat) */
  { {"MANUAL",{0,0,0}}, {"SLOW SINE",{0.50f,0.00f,1}}, {"SQUARE EIGHTHS",{0.80f,1.00f,2}},
    {"CHOPPY RHYTHM",{1.00f,0.90f,4}}, {"FAST VIBRATO",{0.35f,0.10f,4}}, {NULL,{0,0,0}} },
  /* OCTAVE: mix, tone(Hz), split(Hz) */
  /* BUILD57: his Acoustic Bass values (whole guitar, 2.2 kHz), then his
     advice: split 600-900 Hz = bass under, guitar intact above */
  { {"MANUAL",{0,0,0}}, {"DOUBLED BASS",{0.50f,2200,12000}}, {"BASS ONLY",{1.00f,2200,800}},
    {"BIG DRUM",{0.75f,900,400}}, {"SUBTLE SUB",{0.30f,1500,12000}}, {NULL,{0,0,0}} },
};
/* detent reader, EQ10 numbers */
#define NOTCH_GUESS  0.05f    /* first guess of a detent, learned down */
#define NOTCH_FLOOR  0.0015f
#define RESYNC_JUMP  0.30f    /* bigger than a hand: the knob moved elsewhere, no step */
#define MAX_DETENTS  4        /* per block */
#define FAST_MS      70.0f    /* two detents closer than this: a flick */
#define FAST_MULT    5

#define OVERSAMPLE 4
#define MAX_DELAY_SEC 2.0f
#define CHORUS_MAX_MS 60.0f
#define MARK_ON  '0'
#define MARK_OFF '.'

/* gesture: a high state longer than this came from a latched source */
#define LATCH_MS      1000.0f
#define LONG_MS        500.0f        /* NAV: past this, "previous" fires at once */
#define VAL_LONG_MS   2000.0f        /* VALIDATE: the foot door of the pair mode */
#define NAV_SCENES_MS 2000.0f        /* NAV held this long: the page of the scenes */
#define SCN_IDLE_S     12.0f        /* the scenes page, left alone this long, closes */
#define AMP_LONG_MS    800.0f        /* on the amp slot the hold has one meaning only */
#define ANNOUNCE_FRAC  0.45f         /* the announcement starts at this share of the hold */
#define CURWIN_S       0.50f         /* screen editions: encoder 1 moves the cursor this long after switch 1 */
enum { HOLD_NONE = 0, HOLD_PREV, HOLD_PAIR, HOLD_TEMPO, HOLD_NAVMODE, HOLD_AMP, HOLD_BACK, HOLD_FRONT };
static const char *const HOLD_WORD[8] = { "", "BEFORE", "PAIR", "TEMPO", "NAV", "AMP", "PAGE 2", "FRONT" };
#define NAV_LATCH_MS  2500.0f
#define TAP_SAFETY_S  15.0f          /* an armed tap mode nobody uses gives up */
#define POPUP_FREEZE_S 2.0f          /* nothing but LEDs to the screen while a popup shows */

/* ------------------------------------------------------------- math (no libm) */

static inline float clampf(float x, float lo, float hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline float f_exp(float x)
{
    if (x > 80.0f) x = 80.0f;
    if (x < -80.0f) x = -80.0f;
    float k = x * 1.4426950409f;
    int ki = (int)(k >= 0.0f ? k + 0.5f : k - 0.5f);
    float r = x - (float)ki * 0.69314718056f;
    float p = 1.0f + r * (1.0f + r * (0.5f + r * (0.16666667f + r * (0.041666667f
              + r * (0.0083333333f + r * 0.0013888889f)))));
    union { uint32_t u; float f; } c;
    c.u = (uint32_t)(ki + 127) << 23;
    return p * c.f;
}

/* log2 for x > 0: exponent from the bits, mantissa by a short polynomial */
static inline float f_log2(float x)
{
    if (x < 1e-20f) x = 1e-20f;
    union { uint32_t u; float f; } c; c.f = x;
    int e = (int)((c.u >> 23) & 0xFF) - 127;
    c.u = (c.u & 0x007FFFFF) | 0x3F800000;          /* mantissa in [1,2) */
    float m = c.f - 1.0f;                             /* [0,1) */
    /* minimax-ish for log2(1+m) */
    float p = m * (1.4426950f + m * (-0.7213475f + m * (0.4808983f + m * (-0.3606738f
              + m * (0.2626185f + m * (-0.1423536f + m * 0.0411826f))))));
    return (float)e + p;
}

static inline float f_tanh_poly(float x)
{
    if (x > 9.0f) return 1.0f;
    if (x < -9.0f) return -1.0f;
    float e = f_exp(2.0f * x);
    return (e - 1.0f) / (e + 1.0f);
}

#ifdef MFX_FAST_TANH
/* The saturators call tanh up to sixteen times per sample (two of them, four
   times oversampled, two stages each), and every call costs an exp AND a
   divide. A table of 2048 points over +-8 is accurate to 6e-6 — a hundred
   decibels under a signal we are deliberately distorting — and shared by
   every instance. Measured: a quarter of the whole plugin's cost. */
#define TANH_N 2048
static float TANH_TAB[TANH_N + 1];
static int   TANH_READY = 0;
static void tanh_build(void)
{
    if (TANH_READY) return;
    for (int i = 0; i <= TANH_N; ++i)
        TANH_TAB[i] = f_tanh_poly(-8.0f + 16.0f * (float)i / (float)TANH_N);
    TANH_READY = 1;
}
static inline float f_tanh(float x)
{
    if (x >= 8.0f) return 1.0f;
    if (x <= -8.0f) return -1.0f;
    float p = (x + 8.0f) * ((float)TANH_N / 16.0f);
    int i = (int)p;
    /* x just under 8 can round p up to TANH_N, and i+1 would then read past
       the table — caught by the sanitizer, never by a timing test */
    if (i >= TANH_N) return TANH_TAB[TANH_N];
    if (i < 0) return TANH_TAB[0];
    float f = p - (float)i;
    return TANH_TAB[i] + f * (TANH_TAB[i + 1] - TANH_TAB[i]);
}
#else
static void tanh_build(void) { }
static inline float f_tanh(float x) { return f_tanh_poly(x); }
#endif

static inline float db2gain(float db) { return f_exp(db * 0.11512925f); }
static inline float gain2db(float g)  { return 6.0205999f * f_log2(g); }

/* sin for x in [-pi, pi] (reduced to [-pi/2, pi/2] by reflection) */
static inline float f_sin_pm_pi(float x)
{
    const float PI = 3.14159265f, HP = 1.57079633f;
    if (x > HP) x = PI - x;
    else if (x < -HP) x = -PI - x;
    float x2 = x * x;
    return x * (1.0f + x2 * (-0.16666667f + x2 * (0.0083333333f
             + x2 * (-0.00019841270f + x2 * 2.7557319e-6f))));
}

/* sin/cos of a phase in turns [0,1) */
static inline float f_sin_turn(float t)
{
    return f_sin_pm_pi((t - 0.5f) * 6.28318531f) * -1.0f;
}
static inline float f_cos_turn(float t)
{
    t += 0.25f;
    if (t >= 1.0f) t -= 1.0f;
    return f_sin_turn(t);
}

/* tan(x) for 0 < x < pi/2 */
static inline float f_tan(float x)
{
    float s = f_sin_pm_pi(x);
    float c = f_sin_pm_pi(1.57079633f - x);
    if (c < 1e-6f) c = 1e-6f;
    return s / c;
}

/* 4-point Hermite interpolation, t in [0,1) between x0 and x1 */
static inline float hermite(float xm1, float x0, float x1, float x2, float t)
{
    float c0 = x0;
    float c1 = 0.5f * (x1 - xm1);
    float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + c0;
}

#include "splice_engine.h"                 /* MOD / TONE3000 Splice Shifter, MIT (MFX BUILD57) */
#include "octaver_engine.h"                /* his OCTAVER BUILD12, the three voices (MFX BUILD54) */
#include "reverb_block.h"

/* ------------------------------------------------------------- amp hook
 * The amp (a NAM model) lives in C++ and cannot be linked into the plain C
 * build, so it is reached through three WEAK symbols. Built alone, mfx.c
 * links fine and they stay null — the chain simply has no amp, and the
 * native bench keeps working. Built together with mfx_nam.cpp, the linker
 * fills them in and the amp sits between SOLO and CHORUS, which is where an
 * amplifier belongs: after everything that drives it, before the effects
 * that would otherwise be saturated by it.
 *
 * One model at a time, as in Rémy's own plugin: the three slots hold three
 * paths, not three networks. Loading is fast enough that switching at the
 * foot reloads.  */
__attribute__((weak)) void *mfx_amp_create(double rate);
__attribute__((weak)) void  mfx_amp_destroy(void *ctx);
__attribute__((weak)) void  mfx_amp_process(void *ctx, float *buf, uint32_t n);
__attribute__((weak)) const char *mfx_amp_engine(void);

/* --------------------------------------------------------------- filters */

typedef struct { float b0, b1, b2, a1, a2, z1, z2; } Biquad;

static inline float bq_run(Biquad *f, float x)
{
    float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

static void bq_reset(Biquad *f) { f->z1 = f->z2 = 0.0f; }

static void bq_lpf(Biquad *f, float fc, float fs, float q)
{
    fc = clampf(fc, 10.0f, fs * 0.45f);
    float w = f_tan(3.14159265f * fc / fs);
    float w2 = w * w, n = 1.0f / (1.0f + w / q + w2);
    f->b0 = w2 * n; f->b1 = 2.0f * f->b0; f->b2 = f->b0;
    f->a1 = 2.0f * (w2 - 1.0f) * n; f->a2 = (1.0f - w / q + w2) * n;
}

static void bq_peak(Biquad *f, float fc, float fs, float q, float gain_db)
{
    fc = clampf(fc, 10.0f, fs * 0.45f);
    float A = f_exp(gain_db * 0.057564627f);
    float w = f_tan(3.14159265f * fc / fs);
    float w2 = w * w;
    float n = 1.0f / (1.0f + w / (A * q) + w2);
    f->b0 = (1.0f + w * A / q + w2) * n;
    f->b1 = 2.0f * (w2 - 1.0f) * n;
    f->b2 = (1.0f - w * A / q + w2) * n;
    f->a1 = f->b1;
    f->a2 = (1.0f - w / (A * q) + w2) * n;
}

#define BW4_Q1 0.54119610f
#define BW4_Q2 1.30656296f

typedef struct { float a, x1, y1; } Hpf1;   /* one-pole high pass */
static void hp1_set(Hpf1 *h, float fc, float fs) { h->a = 1.0f / (1.0f + 6.28318531f * fc / fs); }
static inline float hp1_run(Hpf1 *h, float x)
{
    float y = h->a * (h->y1 + x - h->x1);
    h->x1 = x; h->y1 = y;
    return y;
}

typedef struct { float a, y1; } Lpf1;       /* one-pole low pass */
static void lp1_set(Lpf1 *l, float fc, float fs)
{
    float k = 6.28318531f * fc / fs;
    l->a = k / (1.0f + k);
}
static inline float lp1_run(Lpf1 *l, float x) { l->y1 += l->a * (x - l->y1); return l->y1; }

/* parameter smoother, ~10 ms, so knobs never zip */
typedef struct { float cur, tgt, a; } Sm;
static void  sm_init(Sm *s, float fs, float v) { s->a = 1.0f - f_exp(-1.0f / (0.010f * fs)); s->cur = s->tgt = v; }
static inline float sm_run(Sm *s) { s->cur += s->a * (s->tgt - s->cur); return s->cur; }

#include "amp_block.h"

/* --------------------------------------------------------- crossfade block */

typedef struct { float pos; bool target; } Xfade;

static inline void xfade_step(Xfade *x, float step)
{
    if (step <= 0.0f) { x->pos = x->target ? 1.0f : 0.0f; return; }
    if (x->target) { x->pos += step; if (x->pos > 1.0f) x->pos = 1.0f; }
    else           { x->pos -= step; if (x->pos < 0.0f) x->pos = 0.0f; }
}

static inline float xfade_mix(const Xfade *x, float dry, float wet)
{
    if (x->pos <= 0.0f) return dry;
    if (x->pos >= 1.0f) return wet;
    float t = x->pos * 0.25f;                 /* quarter turn */
    return dry * f_cos_turn(t) + wet * f_sin_turn(t);
}

/* ------------------------------------------------------------- saturators */

/* The fuzz without its aliasing (BUILD58 and later). The double tanh of the fuzz
   folds a guitar's upper harmonics back under the note even four times
   oversampled. First-order antiderivative anti-aliasing: instead of the curve
   F at the sample, take the mean of F between the previous sample and this
   one, which is (AD(x) - AD(x_prev)) / (x - x_prev), AD being the integral of
   F. Both are tabulated once, in double: the difference of two close
   antiderivatives leaves nothing of a float. */
#define ADAA_N     4096             /* steps over -8 .. +8 */
#define ADAA_STEP  (1.0 / 256.0)
#define ADAA_SMALL 1e-6             /* under this the quotient is 0/0: read F itself, halfway */
static double ADAA_F[ADAA_N + 1];
static double ADAA_AD[ADAA_N + 1];
static int    ADAA_READY = 0;

static void adaa_build(void)
{
    if (ADAA_READY) return;
    for (int i = 0; i <= ADAA_N; ++i) {
        const float x = (float)((double)i * ADAA_STEP - 8.0);
        ADAA_F[i] = (double)f_tanh_poly(2.5f * f_tanh_poly(1.5f * x));
    }
    double sum = 0.0, before = ADAA_F[0];
    ADAA_AD[0] = 0.0;
    for (int i = 1; i <= ADAA_N; ++i) {                    /* trapezoids */
        const double here = ADAA_F[i];
        sum += (before + here) * (0.5 * ADAA_STEP);
        ADAA_AD[i] = sum;
        before = here;
    }
    ADAA_READY = 1;
}

/* the integral of the fuzz curve; beyond the table the curve is flat, its integral a line */
static inline double adaa_integral(double x)
{
    if (x <= -8.0) return ADAA_F[0] * (x + 8.0) + ADAA_AD[0];
    if (x >= 8.0)  return ADAA_F[ADAA_N] * (x - 8.0) + ADAA_AD[ADAA_N];
    const double p = (x + 8.0) * (1.0 / ADAA_STEP);
    int i = (int)p;
    if (i > ADAA_N - 1) i = ADAA_N - 1;
    const double t = (p - (double)i) * ADAA_STEP;
    const double half_slope = (ADAA_F[i + 1] - ADAA_F[i]) * (1.0 / ADAA_STEP) * 0.5;
    return ADAA_AD[i] + t * ADAA_F[i] + t * (half_slope * t);
}

static inline double adaa_curve(double x)
{
    if (x <= -8.0) return ADAA_F[0];
    if (x >= 8.0)  return ADAA_F[ADAA_N];
    const double p = (x + 8.0) * (1.0 / ADAA_STEP);
    int i = (int)p;
    if (i > ADAA_N - 1) i = ADAA_N - 1;
    const double t = (p - (double)i) * ADAA_STEP;
    return ADAA_F[i] + t * ((ADAA_F[i + 1] - ADAA_F[i]) * (1.0 / ADAA_STEP));
}

typedef struct {
    Hpf1   tighten;
    Biquad character;
    bool   has_character;
    Biquad up1, up2, up3, down1, down2, down3;   /* oversampling filters */
    Hpf1   dc;
    Biquad presence;
    Biquad cab1, cab2;
    Sm     pregain, makeup;
    float  bias;
    /* its own noise gate: a pushed fuzz hisses, and it must not eat the tail
       of a note, so it listens to what comes IN and acts on what goes OUT */
    float  g_env, g_att, g_rel, g_thr, g_g;
    float  sag_env, sag_att, sag_rel;   /* power-supply sag: bias and gain give way on a loud attack */
    int    type;                     /* drive: 0 crunch 1 lamp ; fuzz: 2 */
    float  tone_cached, amount_cached, level_cached;
    int    type_cached;
    double adaa_x, adaa_ad;          /* the fuzz: the previous input and its integral */
} Sat;

static inline void bq_coefs(Biquad *f, float b0, float b1, float b2, float a1, float a2)
{
    f->b0 = b0; f->b1 = b1; f->b2 = b2; f->a1 = a1; f->a2 = a2;
}

static void sat_init(Sat *s, float fs, int type)
{
    memset(s, 0, sizeof(*s));
    s->type = type;
    float ofs = fs * OVERSAMPLE;
    float fcut = fs * 0.42f; if (fcut > 20000.0f) fcut = 20000.0f;
    bq_lpf(&s->up1, fcut, ofs, BW4_Q1);   bq_lpf(&s->up2, fcut, ofs, BW4_Q2);
    bq_lpf(&s->down1, fcut, ofs, BW4_Q1); bq_lpf(&s->down2, fcut, ofs, BW4_Q2);
    s->up3.b0 = 1.0f; s->down3.b0 = 1.0f;          /* a third section that does nothing, unless below */
    adaa_build();
    s->adaa_ad = adaa_integral(0.0);
    if (fs > 47990.0f && fs < 48010.0f) {
        /* At 48 kHz, where the Dwarf runs: a sixth-order elliptic low-pass designed
           for this rate (passband to 20 kHz at 192 kHz, 0.1 dB of ripple, the images
           80 dB down), in place of the fourth-order Butterworth. */
        static const float ELLIPTIC_48K[3][5] = {       /* b0, b1, b2, a1, a2 of each section */
            { 0.0020059892f, 0.00261974451f, 0.0020059892f, -1.39023793f, 0.506961167f },
            { 1.0f, -0.37414071f, 1.0f, -1.40929461f, 0.668964267f },
            { 1.0f, -0.871834219f, 1.0f, -1.48109961f, 0.884748459f }
        };
        const float (*e)[5] = ELLIPTIC_48K;
        bq_coefs(&s->up1, e[0][0], e[0][1], e[0][2], e[0][3], e[0][4]);
        bq_coefs(&s->up2, e[1][0], e[1][1], e[1][2], e[1][3], e[1][4]);
        bq_coefs(&s->up3, e[2][0], e[2][1], e[2][2], e[2][3], e[2][4]);
        bq_coefs(&s->down1, e[0][0], e[0][1], e[0][2], e[0][3], e[0][4]);
        bq_coefs(&s->down2, e[1][0], e[1][1], e[1][2], e[1][3], e[1][4]);
        bq_coefs(&s->down3, e[2][0], e[2][1], e[2][2], e[2][3], e[2][4]);
    }
    hp1_set(&s->dc, 10.0f, ofs);
    bq_peak(&s->presence, 2600.0f, fs, 1.0f, 3.0f);
    s->sag_att = 1.0f - f_exp(-1.0f / (0.003f * fs));
    s->sag_rel = 1.0f - f_exp(-1.0f / (0.090f * fs));
    sm_init(&s->pregain, fs, 1.0f); sm_init(&s->makeup, fs, 1.0f);
    s->g_att = 1.0f - f_exp(-1.0f / (0.002f * fs));
    s->g_rel = 1.0f - f_exp(-1.0f / (0.080f * fs));
    s->g_g = 1.0f;
    s->tone_cached = -1.0f; s->amount_cached = -1.0f; s->level_cached = -1000.0f;
    s->type_cached = -1;
}

static void sat_update(Sat *s, float fs, float amount, float tone, float level_db, int type)
{
    amount = clampf(amount, 0.0f, 1.0f);
    if (type != s->type_cached) {
        s->type_cached = type; s->type = type;
        if (type == 0) {            /* CRUNCH */
            hp1_set(&s->tighten, 220.0f, fs); s->has_character = false;
            s->bias = 0.12f;
        } else if (type == 1) {     /* LAMPE */
            hp1_set(&s->tighten, 120.0f, fs);
            bq_peak(&s->character, 1500.0f, fs, 0.8f, 2.5f); s->has_character = true;
            s->bias = 0.08f;
        } else {                    /* FUZZ */
            hp1_set(&s->tighten, 80.0f, fs);
            bq_peak(&s->character, 900.0f, fs, 0.9f, 2.0f); s->has_character = true;
            s->bias = 0.15f;
        }
        s->amount_cached = -1.0f;
    }
    if (amount != s->amount_cached || level_db != s->level_cached) {
        s->amount_cached = amount; s->level_cached = level_db;
        /* makeup laws measured on a -23 dBFS sine: output within +-1 dB of
           the input over the whole range (BUILD1 survey) */
        float g_db, mk;
        if (type == 0)      { g_db = 10.0f + 36.0f * amount; mk = 0.6f * g_db + 4.0f;  if (mk > 23.0f) mk = 23.0f; }
        else if (type == 1) { g_db = 6.0f + 30.0f * amount;  mk = 0.9f * g_db;         if (mk > 23.5f) mk = 23.5f; }
        else                { g_db = 14.0f + 36.0f * amount; mk = 0.6f * g_db + 11.0f; if (mk > 23.0f) mk = 23.0f; }
        s->pregain.tgt = db2gain(g_db);
        s->makeup.tgt  = db2gain(level_db - mk);
    }
    if (tone != s->tone_cached) {
        s->tone_cached = tone;
        bq_lpf(&s->cab1, tone, fs, BW4_Q1);
        bq_lpf(&s->cab2, tone, fs, BW4_Q2);
    }
}

static inline float sat_shape(const Sat *s, float u, float sag)
{
    /* sag pushes the bias further (more asymmetry, more even harmonics) as
       the note hits, then lets it recover: the "bloom" of a tube stage */
    u += s->bias * (1.0f + 1.5f * sag);
    if (s->type == 0) {             /* crunch: tanh then hard-ish second stage */
        float a = f_tanh(u);
        return f_tanh(1.9f * a) * 0.5263f + 0.4737f * a;
    } else if (s->type == 1) {      /* lamp: soft */
        return f_tanh(u);
    }
    return f_tanh(2.5f * f_tanh(1.5f * u));   /* fuzz: double tanh, tight */
}

static inline float sat_run(Sat *s, float x)
{
    /* Its own noise gate: it LISTENS to what comes in, before any gain, and
       ACTS on what goes out — a pushed drive or fuzz turns the guitar's hiss
       into a roar, and a gate after the saturation would mistake that roar
       for playing. Hysteresis: open above the threshold, fully shut at half
       of it, a quick opening and a slow release so a note's tail survives.
       (Declared since BUILD30 but never wired in until BUILD47.) */
    float gv = 1.0f;
    if (s->g_thr > 0.0f) {
        const float ax = x < 0.0f ? -x : x;
        s->g_env += (ax > s->g_env ? s->g_att : s->g_rel) * (ax - s->g_env);
        const float want = s->g_env >= s->g_thr ? 1.0f
                         : (s->g_env <= s->g_thr * 0.5f ? 0.0f
                            : (s->g_env - s->g_thr * 0.5f) / (s->g_thr * 0.5f));
        s->g_g += (want > s->g_g ? 0.02f : 0.0009f) * (want - s->g_g);
        gv = s->g_g * s->g_g;
    }
    x = hp1_run(&s->tighten, x);
    if (s->has_character) x = bq_run(&s->character, x);
    x *= sm_run(&s->pregain);
    /* sag: follow the driven level, give back up to 25 % of the gain on a hit */
    float a = x < 0 ? -x : x; if (a > 4.0f) a = 4.0f;
    s->sag_env += (a > s->sag_env ? s->sag_att : s->sag_rel) * (a - s->sag_env);
    float sag = s->sag_env * 0.25f; if (sag > 1.0f) sag = 1.0f;
    x *= 1.0f - 0.25f * sag;
    float acc = 0.0f;
    for (int k = 0; k < OVERSAMPLE; ++k) {
        float u = (k == 0) ? x * (float)OVERSAMPLE : 0.0f;
        u = bq_run(&s->up3, bq_run(&s->up2, bq_run(&s->up1, u)));
        if (s->type == 2) {
            /* the fuzz: the mean of its curve since the last sample (see adaa_build) */
            const double xd = (double)u + (double)(s->bias * (1.0f + 1.5f * sag));
            const double ad = adaa_integral(xd);
            const double dx = xd - s->adaa_x;
            if (dx > ADAA_SMALL || dx < -ADAA_SMALL) u = (float)((ad - s->adaa_ad) / dx);
            else u = (float)adaa_curve(0.5 * (xd + s->adaa_x));
            s->adaa_x = xd; s->adaa_ad = ad;
        } else {
            u = sat_shape(s, u, sag);
        }
        u = hp1_run(&s->dc, u);
        u = bq_run(&s->down3, bq_run(&s->down2, bq_run(&s->down1, u)));
        acc = u;
    }
    acc = bq_run(&s->presence, acc);
    acc = bq_run(&s->cab2, bq_run(&s->cab1, acc));
    return acc * sm_run(&s->makeup) * gv;
}

/* Levels evened out across the board (the sound pass of 2026-12-02): with every
   effect at its default settings, switching one on no longer jumps the volume.
   Measured on his guitar chords, set by ear; each is a gain on the effect's
   own output, before its fade. */
/* One set per edition: the electric guitar and the acoustic do not drive the
   same effects the same way. The figures are those of the installed builds,
   to the last bit. */
#ifdef MFX_ACOUSTIC
#define TRIM_DRIVE   1.10917485f   /* +0.9 dB */
#define TRIM_SOLO    1.33352137f   /* +2.5 dB (the compressor) */
#define TRIM_AMP     1.0f
#define TRIM_OCTAVE  1.1614486f   /* +1.3 dB */
#define TRIM_CHORUS  1.23026872f   /* +1.8 dB */
#define TRIM_TREM    0.785235643f  /* -2.1 dB */
#else
#define TRIM_DRIVE   0.803526163f  /* -1.9 dB */
#define TRIM_SOLO    1.0f
#define TRIM_AMP     0.732824564f  /* -2.7 dB */
#define TRIM_OCTAVE  1.12201846f   /* +1.0 dB */
#define TRIM_CHORUS  1.20226443f   /* +1.6 dB */
#define TRIM_TREM    0.803526163f  /* -1.9 dB */
#endif
#define TRIM_FUZZ    0.638263464f  /* -3.9 dB (the acoustic edition has no fuzz) */
#define DELAY_DRY_DIP 0.07742858f  /* the delay playing: the direct sound gives 0.7 dB to the repeats */
#define REVERB_LIFT   0.0839269161f /* the reverb playing: +0.7 dB on the whole */

enum { PRE_OCT, PRE_FUZZ, PRE_DRIVE, PRE_SOLO, PRE_AMP };
#ifdef MFX_ACOUSTIC
/* preamp (pickup correction) -> compressor -> drive -> octave: the octave
   tracks a corrected, even signal best, and drive after compression keeps
   the strumming dynamics from swinging the distortion */
static const int PRE_ORDER[] = { PRE_OCT, PRE_AMP, PRE_SOLO, PRE_DRIVE };
#else
static const int PRE_ORDER[] = { PRE_OCT, PRE_FUZZ, PRE_DRIVE, PRE_SOLO, PRE_AMP };
#endif
#define PRE_N ((int)(sizeof(PRE_ORDER) / sizeof(PRE_ORDER[0])))

/* ---------------------------------------------------------------- display */

typedef struct {
    LV2_HMI_Addressing addr;
    uint32_t caps;                   /* 0 = unknown = everything allowed */
    char label[9], value[9], unit[9];
    char c_label[9], c_value[9], c_unit[9];
    float indicator, c_indicator;
    int   led_colour, c_led_colour;
    bool  led_blink, c_led_blink;
    int   led_blink_ms, c_led_blink_ms; /* 0 = preset Fast; else on=off=ms (tempo) */
    bool  led_dirty;
    bool  has_bar;                   /* SELECT and the encoders drive an indicator */
    bool  no_led;                    /* encoder surfaces: no LED, save the messages */
} Disp;

#define CAPS_ALL 0xFFu
static inline uint32_t caps_of(const Disp *d) { return d->caps ? d->caps : CAPS_ALL; }

/* ----------------------------------------------------------------- plugin */

/* ---------------------------------------------------------------- state
 * Everything the pedal is, saved by the plugin itself inside the pedalboard.
 * Before this, what was set on the Dwarf survived only if the host honoured
 * the write-back of each port, and the settings of the fifteen amps not
 * playing were saved nowhere. Versioned, so an older image is refused rather
 * than misread. */
#define MFX_STATE_VERSION 4u
typedef struct {
    uint32_t version, n_ports, n_fx, n_amp, n_set;
    int32_t  amp_cur, amp_on, rev_on, amp_shown, rev_shown, amp_live, rev_live;
    int32_t  fx_on[N_FX], fx_live[N_FX], fx_shown[N_FX];
    float    amp_set[AMP_N][AMP_SET_N];
    float    pval[N_PORTS];
} MfxImage;

typedef struct Mfx {
    float *port[N_PORTS];
    float  dummy[N_PORTS];
    float  fs;

    /* --- state --- */
    bool  fx_on[N_FX];
    bool  fx_shown[N_FX];            /* false: the cursor skips it (its own switch still works) */
    bool  fx_live[N_FX];             /* false: it leaves the chain entirely and costs nothing */
    int   sel;
    bool  first_run;
    float last[N_PORTS];
    uint64_t high_since[N_PORTS];    /* when the port last went high */
    uint32_t block;                  /* frames of the block being played */

    /* nav gesture */
    bool  nav_held;
    bool  nav_hold_fired;
    /* the "screen" editions (MFX_SCREEN_ED): two switches, three encoders.
       back = the pedal turned round (page 2 on encoders 1-3, switch 1 held);
       curwin_end = until then, right after switch 1, encoder 1 is the cursor */
    bool     back;
    bool     back_enc;               /* the back came up by itself, under an encoder of the second page: a turn of the first page's gives the front back */
    uint64_t curwin_end;                      /* unused since BUILD52 */
    /* the line of the back, per slot: the fine settings first, then the
       three chain lines (CHAIN, CYCLE, LOOPER) */
    int      back_row[N_SLOT];
    uint64_t tap_port_last;                   /* the Tap footswitch: time of its last press */
    /* the looper's cut: MFX keeps the truth. cut_in[s] = this slot was taken
       down by the cut and comes back with it; cut_mem[s] = what it was */
    bool     cut_active;
    uint8_t  follow_shown[N_FX + 2];          /* 0 = read the port, 1 = free, 2 = follow (until the port says so) */
    bool     cut_in[N_FX + 2], cut_mem[N_FX + 2];
    bool  nav_press_was_tempo;       /* sel AT PRESS was DELAY or TREM */
    uint64_t nav_press_time;
    uint64_t val_press_time;
    bool     val_fired;
    uint64_t fx_press_time[N_FX];    /* a dedicated switch held: it points its effect */
    bool     fx_fired[N_FX];
    /* what a held switch is heading for, announced from half way: the word on
       the switch itself, the filling bar on encoder 2 (the tuner's rule —
       the foot reads instead of counting) */
    int      hold_what;              /* HOLD_NONE / HOLD_PREV / HOLD_PAIR / HOLD_TEMPO / HOLD_NAVMODE */
    float    hold_prog;              /* 0..1 from half way to the door */
    uint64_t now;

    /* tap tempo */
    bool     tap_mode;
    int      tap_count;              /* 0 = waiting the first click, 1 = waiting the second */
    uint64_t tap_last_press;
    uint64_t tap_last_activity;
    float    dl_time_target_ms;      /* THE tempo of the pedal */
    bool     nav_consumed;           /* this NAV press only exited tap mode */

    /* parameter remotes and their write-back mirror */
    float    pval[N_PORTS];          /* authoritative value of the 18 encoder-reachable params */
    float    shadow[N_PORTS];        /* what we believe the host holds */
    uint64_t pending[N_PORTS];       /* 0, or the deadline of a request in flight */
    const LV2_ControlInputPort_Change_Request *portreq;
    float    enc_notch[2 * N_ENC];   /* learned detent size per encoder, both pages */
    uint64_t enc_last_detent[2 * N_ENC];
    int      enc_fx;                 /* effect the encoders were last mapped to */

    /* popup */
    bool     popup_pending;
    int      popup_wait_ticks;
    LV2_HMI_Addressing popup_addr;
    char     popup_title[9], popup_body[12];
    uint32_t freeze_smp;             /* > 0: screen frozen (popup showing) */

    /* menus */
    int    menu_shown[N_FX];         /* what each menu port currently reads */

    /* two effects, one under each switch. CHOOSE: each switch walks its own side
       through the effects; LIVE (locked): each switch plays its effect. */
    enum { PAIR_OFF = 0, PAIR_CHOOSE, PAIR_LIVE } pair_state;
    bool   pair_known;               /* a pair was locked once: the mode reopens on it */
    int    pair_nav, pair_val;       /* the effect under each switch */
    int    pair_known_nav, pair_known_val;   /* the last pair locked: the mode opens on it again */
    int    pair_last;                /* the one whose switch was pressed last: the encoders follow it */
    int    pair_saved_sel;           /* where the cursor was when the mode opened */
    float  pair_hold_nav, pair_hold_val;   /* in the pair, how far each held switch is from its door (0..1) */

    /* tuner (dwarf-tuner v18 core, used whole) */
    TunerCore *tuner;
    TunerUI    tun_ui;               /* the sink must outlive the call, the core keeps a pointer */
    bool   tuner_on;                 /* the cursor sits on TUNER and it was started */
    char   tun_needle[TUNER_LABEL_LEN + 1], tun_value[9];
    bool   tun_heard;                /* a pitch is being named right now */
    int    tun_prime;                /* feeds the core one short press so it starts muted */
    int    tun_led;
    float  tun_cents, tun_freq;

    /* tremolo */
    float  trem_phase;
    Sm     trem_depth, trem_shape;
    Xfade  xf_trem;
    bool   trem_sync;                /* reset the phase on the next tap */

    /* --- DSP --- */
    float env;                       /* gate envelope */
    float gate_att, gate_rel;
    bool  gate_open;
    Sm    gate_gain;

    Sat   fuzz, drive;
    Xfade xf_fuzz, xf_drive, xf_solo, xf_chorus, xf_oct;

    /* the amp: a cursor position, never a mark in the state row — an
       amplifier is not something you switch off inside a song, you change it */
    /* state */
    LV2_URID urid_state, urid_chunk;
    LV2_URID urid_names;             /* the names of the scenes, a property of their own (BUILD75) */
    char     names_in[N_SCENE][SCENE_NAME_N + 1];   /* restored by the host's thread, taken by run() */
    int      names_ready;
    Mc6      mc6;                    /* BUILD71 */
    MfxImage img_in;                 /* written by restore(), applied by run() */
    volatile int img_ready;

    RevBlock revb;
    bool     rev_on;
    bool     amp_live, amp_shown, rev_live, rev_shown;   /* derived from their chain ports */
    float    rev_in, rev_dry;        /* switching off stops the feed, the tail rings on */
    Xfade    xf_rev;

    AmpBlock ampb;
    bool     amp_on;
    int      amp_cur;                /* which of the six is playing */
    bool     amp_pick;               /* in the "change amp" mode */
    float    amp_set[AMP_N][7];      /* gain, master, mid, bass, treble, level, gate */
    Xfade    xf_amp;

    /* the amp, if this build has one */
    void *amp;

    /* octave down, first in the chain: it wants a clean signal */
    OctEng   oct;
    float   *oct_buf;
    Splice   splice;
    float    oct_tone_cached, oct_split_cached;

    /* solo */
    float  cmp_env; float cmp_att, cmp_rel;
    float  cmp_red, cmp_red_step; int cmp_cnt;
    Biquad body; float body_cached;
    Sm     solo_level; Sm solo_makeup;
    float  solo_ratio, solo_thr_db, solo_slope;

    /* chorus: two voices in opposite LFO phase */
    float *ch_buf; uint32_t ch_len, ch_w;
    float  ch_phase;
    Hpf1   ch_hp;
    Lpf1   ch_lp;                    /* wet damping: the doubled guitar sits a little behind */
    Sm     ch_mix;

    /* delay */
    float *dl_buf; uint32_t dl_len, dl_w;
    float  dl_time_smp;
    Lpf1   dl_tone;
    float  dl_tone_cached;
    float  wow_phase, flutter_phase;
    Sm     dl_fb;
    float  dl_in_gain;
    float  dl_wet_gain;

    /* --- HMI --- */
    const LV2_HMI_WidgetControl *hmi;
    Disp  disp[N_DISP];
    bool     hello_done;             /* the build number shown once on the screen */
    double   cpu_us;                 /* smoothed time spent in run(), microseconds per block */
    uint32_t cpu_nframes;            /* the host's block size, needed to turn that into a share */
    uint32_t cpu_acc;                /* the figure is refreshed twice a second, not every tick */
    bool     cpu_show;
    int      extra_sel_of[N_SLOT];              /* kept per slot: coming back to an effect finds
                                        the setting you were on, not the first one */
    int      cfg_fx;                 /* the effect the setup page points at */
    float    lv_ch, lv_tr, lv_dl;    /* the three levels, glided */
    int      scene_cur;              /* 0 none, 1..4 the last recalled or saved */
    bool     scn_open;               /* the page of the scenes (switch 1 held two seconds) */
    float    scn_idle;               /* seconds left before the scenes page closes by itself */
    float    scn_hold;               /* switch 2 kept down on a scene: how far from SAVE (0..1) */
    bool     scn_by_press;           /* the page was opened by the press still under the foot */
    int      nav_stage;              /* switch 1 kept down: 0 next, 1 previous, 2 the scenes */
    float    nav_prog;               /* stage 1: how far from the scenes (0..1) */
    int      scn_row;                /* the line under the bar, 0..N_SCENE-1 */
    char     scene_name[N_SCENE][SCENE_NAME_N + 1];   /* written on the pedal; kept with the pedalboard's state */
    bool     scn_edit;               /* writing the name of the line under the bar */
    int      scn_cursor;             /* the letter being written, then SCN_AT_OK and SCN_AT_CANCEL */
    char     scn_draft[SCENE_NAME_N + 1];   /* the name while it is written: blanks included */
    uint64_t tap_press_t;            /* the Tap footswitch: held = next scene */
    bool     tap_held, tap_hold_fired;
    /* the Dwarf's second page: encoders 4-6, and the footswitches Tap and
       Scene. The first screen names its two feet after the page last touched. */
    bool     on_page2;
    bool     scr2_seen;              /* the Dwarf has shown the second screen once: the pedal no longer turns round by itself */
    /* the web page of the pedal: its two feet (any change of the port is one
       short press, held here for one block) and its three encoders (40
       detents a turn; the knob is put back in the middle when it rests near
       an end, so it never runs out) */
    float    web_foot_last[2];       /* the page's two feet: what each port read last */
    uint32_t web_foot_left[2];       /* a click is a press: the samples it still lasts */
    float    web_enc_last[N_ENC];    /* the page's three knobs: what each port read last */
    float    web_enc_acc[N_ENC];     /* the travel not yet turned into detents */
    double   web_enc_still[N_ENC];   /* seconds since the knob last moved */
    double   web_enc_wait[N_ENC];    /* seconds left for our own recentring to reach the port */
    bool     scn_next_held, scn_next_fired;
    uint64_t scn_next_press_t;
    uint32_t tick_smp, tick_acc;
    uint32_t refresh_acc;
    int      refresh_idx;
    uint32_t led_acc;
    bool     display_dirty;
    float    budget;

    /* the drawn screen: while the host shows it, the firmware's text rests */
    MfxScreen scr;                   /* "screen": the pedal */
    MfxScreen scr2;                  /* "screen2": its fine settings, for the Dwarf's second page */
    WebMirror web;                   /* the same screen, for the web page */
    double    web_since_drawn;       /* with no screen shown on the Dwarf, it is drawn for the page alone */
} Mfx;

/* -------------------------------------------------------- param remotes */

static inline float p_norm(const ParamSpec *s, float v)
{
    if (s->kind == PK_LOG) return clampf(f_log2(v / s->lo) / f_log2(s->hi / s->lo), 0.0f, 1.0f);
    if (s->kind == PK_DIV) return v >= 3.0f ? 1.0f : (v >= 1.5f ? 0.5f : 0.0f);
    return clampf((v - s->lo) / (s->hi - s->lo), 0.0f, 1.0f);   /* PK_STEP too */
}
/* move a parameter by n detents (signed) */
static float p_step(const ParamSpec *s, float v, int n)
{
    if (s->kind == PK_STEP) {                /* integer list, one position per detent */
        int pos = (int)(v + 0.5f) + n;
        if (pos < (int)s->lo) pos = (int)s->lo;
        if (pos > (int)s->hi) pos = (int)s->hi;
        return (float)pos;
    }
    if (s->kind == PK_DIV) {                 /* 1 -> 2 -> 4, one position per detent */
        int pos = v >= 3.0f ? 2 : (v >= 1.5f ? 1 : 0);
        pos += n; if (pos < 0) pos = 0; if (pos > 2) pos = 2;
        return pos == 2 ? 4.0f : (pos == 1 ? 2.0f : 1.0f);
    }
    if (s->kind == PK_LOG) {                 /* step is a ratio */
        float r = 1.0f;
        for (int i = 0; i < (n < 0 ? -n : n); ++i) r *= 1.0f + s->step;
        v = n < 0 ? v / r : v * r;
    } else {
        v += s->step * (float)n;
        /* keep the value on the step grid so the display reads round numbers */
        float k = (v - s->lo) / s->step;
        k = (float)(int)(k + (k >= 0 ? 0.5f : -0.5f));
        v = s->lo + k * s->step;
    }
    return clampf(v, s->lo, s->hi);
}

static void p_format(const ParamSpec *s, float v, char *out /* 9 */)
{
    char tmp[24];
    if (s->kind == PK_STEP && s->port == P_DL_DIV) {          /* show the note value */
        int i = (int)(clampf(v, 0, N_DL_DIV - 1) + 0.5f);
        snprintf(out, 9, "%s", DL_DIV_NAME[i]);
        return;
    }
    if (s->kind == PK_DIV || s->decimals == 0) {
        v = clampf(v, -99999.0f, 99999.0f);
        snprintf(tmp, sizeof tmp, "%d", (int)(v + (v >= 0 ? 0.5f : -0.5f)));
    } else {
        v = clampf(v, -9999.0f, 9999.0f);
        int scale = s->decimals == 1 ? 10 : 100;
        int iv = (int)(v * scale + (v >= 0 ? 0.5f : -0.5f));
        int whole = iv / scale, frac = iv % scale; if (frac < 0) frac = -frac;
        const char *sign = (v < 0 && whole == 0) ? "-" : "";
        if (s->decimals == 1) snprintf(tmp, sizeof tmp, "%s%d.%d", sign, whole, frac);
        else                  snprintf(tmp, sizeof tmp, "%s%d.%02d", sign, whole, frac);
    }
    snprintf(out, 9, "%.8s", tmp);
}

/* ---------------------------------------------------------------- tuner */
/* The core draws through callbacks; we only keep what the two faces need.
   Its own surfaces beyond the main switch are unused here (MFX is mono and
   has no string selector), so anything but TUNER_SURF_MAIN is dropped. */
static void tun_set_label(void *ctx, int surf, const char *text);
static void tun_set_value(void *ctx, int surf, const char *text);
static void tun_set_led(void *ctx, int surf, TunerLed colour, int on_ms, int off_ms);

static const int TUNER_LED_TO_HMI[8] = {
    LV2_HMI_LED_Colour_Off, LV2_HMI_LED_Colour_Red, LV2_HMI_LED_Colour_Green,
    LV2_HMI_LED_Colour_Blue, LV2_HMI_LED_Colour_Yellow, LV2_HMI_LED_Colour_Cyan,
    LV2_HMI_LED_Colour_Magenta, LV2_HMI_LED_Colour_White
};

static void rtrim(char *s);

/* A control OUTPUT can never be shown by a modgui widget — mod-ui indexes
   only the control INPUTS (read in its modgui.js). So the cost is written on
   the three encoders instead, through the screen path we own: microseconds,
   the share of one block in percent, and the block size itself, since the
   first figure means nothing without it. */
/* Encoders 4, 5 and 6 on the tuner slot. Untouched they report the cost;
   turn the fourth and they become the chain setup — which effect, whether
   the cursor still stops on it, whether it is in the chain at all. The page
   only changes face if you touch it. */
static int extra_count(const Mfx *m)
{
    const int s = m->pair_state == PAIR_LIVE ? m->pair_last : m->sel;
    const ParamSpec *t = (s == SLOT_AMP) ? AMP_EXTRA
                       : (s == SLOT_REVERB) ? REV_EXTRA
                       : (s < N_FX ? FX_EXTRA[s] : NULL);
    if (!t) return 0;
    int n = 0;
    while (n < EXTRA_MAX && t[n].label) ++n;
    return n;
}
static const ParamSpec *extra_at(const Mfx *m, int i)
{
    const int s = m->pair_state == PAIR_LIVE ? m->pair_last : m->sel;
    const ParamSpec *t = (s == SLOT_AMP) ? AMP_EXTRA
                       : (s == SLOT_REVERB) ? REV_EXTRA : FX_EXTRA[s];
    return &t[i];
}

/* Page 2. Encoder 4 picks a setting, encoder 5 sets it, encoder 6 takes the
   pointed effect in or out of the chain. Where a slot has no extra setting,
   4 and 5 name an effect and show or hide it instead — nothing is wasted. */
/* the three chain lines of the back: 0 CHAIN (in the sound), 1 CYCLE
   (visited by switch 1), 2 LOOPER (follows the looper's cut) */
static int chain_line_on(const Mfx *m, int sl, int line)
{
    if (line == 0) return slot_live(m, sl) ? 1 : 0;
    if (line == 1) return slot_visible(m, sl) ? 1 : 0;
    if (sl < 0 || sl > N_FX + 1) return 0;
    if (m->follow_shown[sl]) return m->follow_shown[sl] == 2;
    return *m->port[P_FOLLOW0 + sl] > 0.5f;
}
/* which line of the back is chosen: a fine setting (extra_sel_of, shared
   with the text faces) or one of the three chain lines after them */
static int back_row_eff(const Mfx *m)
{
    const int nx = extra_count(m), b = m->back_row[m->sel];
    if (nx <= 0) return 0;
    return (b >= nx && b < nx + 3) ? b : m->extra_sel_of[m->sel] % nx;
}

static void render_cfg(Mfx *m)
{
    const int n = extra_count(m);
    Disp *d4 = &m->disp[D_ENC4], *d5 = &m->disp[D_ENC5], *d6 = &m->disp[D_ENC6];

    if (n > 0) {
        const int sel = m->extra_sel_of[m->sel] % n;
        const ParamSpec *s = extra_at(m, sel);
        /* the title is the only line you really read: it carries the name of
           the setting, and the position goes quietly underneath */
        snprintf(d4->label, sizeof d4->label, "%s", s->label);
        const char *nm4 = value_name(s->port, m->pval[s->port]);
        if (nm4) snprintf(d4->value, sizeof d4->value, "%s", nm4);
        else p_format(s, m->pval[s->port], d4->value);
        snprintf(d4->unit, sizeof d4->unit, "%d/%d", sel + 1, n);
        d4->indicator = (float)(sel + 1) / (float)n;

        snprintf(d5->label, sizeof d5->label, "%s", s->label);
        const char *nm = value_name(s->port, m->pval[s->port]);
        if (nm) snprintf(d5->value, sizeof d5->value, "%s", nm);
        else    p_format(s, m->pval[s->port], d5->value);
        snprintf(d5->unit, sizeof d5->unit, "%s", nm ? "" : s->unit);
        d5->indicator = p_norm(s, m->pval[s->port]);
    } else if (m->cfg_fx >= N_FX + 2) {
        const int k = m->cfg_fx - (N_FX + 2);
        const bool st = m->pval[P_SCENE_MASK0 + k] >= 511.5f;
        snprintf(d4->label, sizeof d4->label, "SCENE");
        snprintf(d4->value, sizeof d4->value, "SCENE %d", k + 1);
        snprintf(d4->unit, sizeof d4->unit, "%d/%d", m->cfg_fx + 1, HUB_N);
        d4->indicator = (float)(m->cfg_fx + 1) / (float)HUB_N;
        snprintf(d5->label, sizeof d5->label, "SAVE");
        snprintf(d5->value, sizeof d5->value, "%s", st ? "STORED" : "EMPTY");
        d5->unit[0] = 0; d5->indicator = st ? 1.0f : 0.0f;
        snprintf(d6->label, sizeof d6->label, "LOAD");
        snprintf(d6->value, sizeof d6->value, "%s", m->scene_cur == k + 1 ? "PLAYING" : "SCENE");
        snprintf(d6->unit, sizeof d6->unit, "%d", k + 1);
        d6->indicator = m->scene_cur == k + 1 ? 1.0f : 0.0f;
        d4->led_colour = d5->led_colour = d6->led_colour = LV2_HMI_LED_Colour_Off;
        for (int q = D_ENC4; q <= D_ENC6; ++q)
            { rtrim(m->disp[q].label); rtrim(m->disp[q].value); rtrim(m->disp[q].unit); }
        return;
    } else {
        const int i = m->cfg_fx;              /* the seven, then the amp and the reverb */
        snprintf(d4->label, sizeof d4->label, "EFFECT");
        snprintf(d4->value, sizeof d4->value, "%s", slot_name(i));
        snprintf(d4->unit, sizeof d4->unit, "%d/%d", i + 1, N_FX + 2);
        d4->indicator = (float)(i + 1) / (float)(N_FX + 2);

        snprintf(d5->label, sizeof d5->label, "CYCLE");
        snprintf(d5->value, sizeof d5->value, "%s", slot_visible(m, i) ? "SHOWN" : "HIDDEN");
        d5->unit[0] = 0;
        d5->indicator = slot_visible(m, i) ? 1.0f : 0.0f;
    }

    /* encoder 6 always says whether what the cursor points at is in the chain */
    const int t = (m->sel < SLOT_TUNER && n > 0) ? m->sel : m->cfg_fx;
    snprintf(d6->label, sizeof d6->label, "CHAIN");
    snprintf(d6->value, sizeof d6->value, "%s", slot_live(m, t) ? "ACTIVE" : "REMOVED");
    snprintf(d6->unit, sizeof d6->unit, "%s", slot_name(t));
    d6->indicator = slot_live(m, t) ? 1.0f : 0.0f;

    d4->led_colour = d5->led_colour = d6->led_colour = LV2_HMI_LED_Colour_Off;
    for (int k = D_ENC4; k <= D_ENC6; ++k)
        { rtrim(m->disp[k].label); rtrim(m->disp[k].value); rtrim(m->disp[k].unit); }
}

static void render_cpu(Mfx *m)
{
    const double block_us = m->cpu_nframes > 0
        ? (double)m->cpu_nframes * 1e6 / (double)m->fs : 0.0;
    const double pct = block_us > 0.0 ? 100.0 * m->cpu_us / block_us : 0.0;

    Disp *d = &m->disp[D_ENC4];
    snprintf(d->label, sizeof d->label, "CPU");
    snprintf(d->value, sizeof d->value, "%d", (int)(m->cpu_us + 0.5));
    snprintf(d->unit, sizeof d->unit, "US");
    d->indicator = clampf((float)(pct / 100.0), 0.0f, 1.0f);
    d->led_colour = LV2_HMI_LED_Colour_Off;

    d = &m->disp[D_ENC5];
    snprintf(d->label, sizeof d->label, "LOAD");
    snprintf(d->value, sizeof d->value, "%d.%d", (int)pct, ((int)(pct * 10.0)) % 10);
    snprintf(d->unit, sizeof d->unit, "PCT");
    d->indicator = clampf((float)(pct / 100.0), 0.0f, 1.0f);
    d->led_colour = LV2_HMI_LED_Colour_Off;

    d = &m->disp[D_ENC6];
    snprintf(d->label, sizeof d->label, "BLOCK");
    snprintf(d->value, sizeof d->value, "%u", (unsigned)m->cpu_nframes);
    snprintf(d->unit, sizeof d->unit, "SMP");
    d->indicator = 0.0f;
    d->led_colour = LV2_HMI_LED_Colour_Off;
    for (int i = D_ENC4; i <= D_ENC6; ++i) { rtrim(m->disp[i].label); rtrim(m->disp[i].value); rtrim(m->disp[i].unit); }
}

static const ParamSpec *enc_spec(const Mfx *m, int page, int e);
static bool slot_on(const Mfx *m, int s);
static bool scene_stored(const Mfx *m, int k);
static int slot_colour(int s);

/* ----------------------------------------------------------- display impl */

static void rtrim(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = 0;
}

static void render_marks(const Mfx *m, char *out /* >= N_FX+1 */)
{
    for (int i = 0; i < N_FX; ++i)
        out[i] = !m->fx_live[i] ? '-' : (m->fx_on[i] ? MARK_ON : MARK_OFF);
    out[N_FX] = 0;
}

static void render_displays(Mfx *m)
{
    char marks[9], caret[9];
    render_marks(m, marks);
    for (int i = 0; i < N_FX; ++i) caret[i] = (i == m->sel) ? '^' : ' ';
    caret[N_FX] = 0;
    rtrim(caret);

    /* ---- the tuner owns both faces while it runs ---- */
    if (m->tuner_on) {
        Disp *dn = &m->disp[D_NAV], *dv = &m->disp[D_VALIDATE];
        snprintf(dn->label, sizeof dn->label, "%s", m->tun_needle);
        snprintf(dn->value, sizeof dn->value, "EXIT");
        dn->unit[0] = 0; dn->led_colour = m->tun_led; dn->led_blink = false; dn->led_blink_ms = 0;
        snprintf(dv->label, sizeof dv->label, "TUNER");
        snprintf(dv->value, sizeof dv->value, "%s", m->tun_value);
        dv->unit[0] = 0; dv->led_colour = m->tun_led; dv->led_blink = false; dv->led_blink_ms = 0;
        for (int i = 0; i < N_FX; ++i) {
            Disp *d = &m->disp[D_DRIVE + i];
            snprintf(d->label, sizeof d->label, "%s", FX_NAME[i]);
            snprintf(d->value, sizeof d->value, "%s", m->fx_on[i] ? "ON" : "OFF");
            d->unit[0] = 0;
            d->led_colour = m->fx_on[i] ? (int)FX_COLOUR[i] : (int)LV2_HMI_LED_Colour_Off;
        }
        Disp *d = &m->disp[D_SELECT];
        snprintf(d->label, sizeof d->label, "TUNER");
        snprintf(d->value, sizeof d->value, "%s", m->tun_needle);
        snprintf(d->unit, sizeof d->unit, "%s", m->tun_value);
        d->indicator = clampf(0.5f + m->tun_cents / 100.0f, 0.0f, 1.0f);
        d->led_colour = LV2_HMI_LED_Colour_Off;
        /* the three bars become the tuning: left full = flat, right full =
           sharp, middle full = in tune, all three full = dead on, all empty
           = nothing heard. Read from across the room, no text needed. */
        {
            int lvl;                                  /* -2 flat .. 0 .. +2 sharp, 3 = nothing */
            if (!m->tun_heard) lvl = 3;
            else if (m->tun_cents < -4.0f) lvl = -1;
            else if (m->tun_cents >  4.0f) lvl =  1;
            else if (m->tun_cents < -2.0f || m->tun_cents > 2.0f) lvl = 0;
            else lvl = 2;                             /* dead on */
            static const char *const BAR_LABEL[3] = { "FLAT", "IN TUNE", "SHARP" };
            for (int e = 0; e < N_ENC; ++e) {
                Disp *de = &m->disp[D_ENC1 + e];
                float full = 0.0f;
                if (lvl == 2) full = 1.0f;
                else if (lvl == 3) full = 0.0f;
                else if (lvl == -1) full = (e == 0) ? 1.0f : 0.0f;
                else if (lvl == 1)  full = (e == 2) ? 1.0f : 0.0f;
                else                full = (e == 1) ? 1.0f : 0.0f;
                snprintf(de->label, sizeof de->label, "%s", BAR_LABEL[e]);
                snprintf(de->value, sizeof de->value, "%s", m->tun_needle);
                snprintf(de->unit, sizeof de->unit, "%s", m->tun_value);
                de->indicator = full;
                de->led_colour = LV2_HMI_LED_Colour_Off;
            }
        }
        for (int i = 0; i < N_DISP; ++i) { rtrim(m->disp[i].label); rtrim(m->disp[i].value); rtrim(m->disp[i].unit); }
        if (m->cpu_show) render_cpu(m); else render_cfg(m);
        return;
    }

    /* ---- composing or playing a pair ---- */
    if (m->pair_state == PAIR_CHOOSE) {
        Disp *dn = &m->disp[D_NAV], *dv = &m->disp[D_VALIDATE];
        /* The text faces of the firmware were left as build 57 wrote them: they
           tell the effect in hand and "PICK 1", not the two effects being
           walked - that is drawn on the screen alone. Kept as the B77 has it. */
        snprintf(dn->label, sizeof dn->label, "%s", slot_name(m->sel));
        snprintf(dn->value, sizeof dn->value, "%s", marks);
        dn->unit[0] = 0;
        dn->led_colour = (m->sel < N_FX && m->fx_on[m->sel]) ? (int)FX_COLOUR[m->sel] : (int)LV2_HMI_LED_Colour_Off;
        dn->led_blink = false; dn->led_blink_ms = 0;
        snprintf(dv->label, sizeof dv->label, "PICK 1");
        snprintf(dv->value, sizeof dv->value, "%s", slot_name(m->sel));
        dv->unit[0] = 0;
        dv->led_colour = LV2_HMI_LED_Colour_Blue;        /* blue: a choice is being made */
        dv->led_blink = true; dv->led_blink_ms = 0;      /* preset Fast: something is expected of you */
    } else if (m->pair_state == PAIR_LIVE) {
        Disp *dn = &m->disp[D_NAV], *dv = &m->disp[D_VALIDATE];
        snprintf(dn->label, sizeof dn->label, "%s",
                 m->pair_nav == SLOT_AMP ? amp_foot_name(m->amp_cur) : slot_name(m->pair_nav));
        snprintf(dn->value, sizeof dn->value, "%s", slot_on(m, m->pair_nav) ? "ON" : "OFF");
        dn->unit[0] = 0;
        dn->led_colour = slot_on(m, m->pair_nav) ? slot_colour(m->pair_nav) : (int)LV2_HMI_LED_Colour_Off;
        dn->led_blink = false; dn->led_blink_ms = 0;
        snprintf(dv->label, sizeof dv->label, "%s",
                 m->pair_val == SLOT_AMP ? amp_foot_name(m->amp_cur) : slot_name(m->pair_val));
        snprintf(dv->value, sizeof dv->value, "%s", slot_on(m, m->pair_val) ? "ON" : "OFF");
        dv->unit[0] = 0;
        dv->led_colour = slot_on(m, m->pair_val) ? slot_colour(m->pair_val) : (int)LV2_HMI_LED_Colour_Off;
        dv->led_blink = false; dv->led_blink_ms = 0;
    }

    bool arming = m->tap_mode;
    bool pair_owns = (m->pair_state != PAIR_OFF);

    /* NAV closes the tempo mode, so while it is armed it says so */
    Disp *d = &m->disp[D_NAV];
    if (!pair_owns) {
    if (arming || (m->amp_pick && m->sel == SLOT_AMP)) {
        snprintf(d->label, sizeof d->label, "OK");
        snprintf(d->value, sizeof d->value, "%s", marks);
        d->unit[0] = 0;
        d->led_colour = m->amp_pick ? (int)AMP_COLOUR : (int)TEMPO_COLOUR;
        d->led_blink = false;
        d->led_blink_ms = 0;
    } else {
    snprintf(d->label, sizeof d->label, "%s", m->sel == SLOT_AMP ? amp_foot_name(m->amp_cur) : slot_name(m->sel));
    snprintf(d->value, sizeof d->value, "%s", m->sel == SLOT_TUNER ? "TUNE"
             : (m->sel == SLOT_AMP ? "AMP" : (m->sel == SLOT_REVERB ? "REVERB" : marks)));
    d->unit[0] = 0;
    d->led_colour = (m->sel == SLOT_REVERB) ? (m->rev_on ? (int)REV_COLOUR : (int)LV2_HMI_LED_Colour_Off)
                  : (m->sel == SLOT_AMP) ? (m->amp_on ? (int)AMP_COLOUR : (int)LV2_HMI_LED_Colour_Off)
                  : ((m->sel < N_FX && m->fx_on[m->sel]) ? (int)FX_COLOUR[m->sel] : (int)LV2_HMI_LED_Colour_Off);
    d->led_blink = false;
    }
    }

    /* VALIDATE is the switch whose role changes: it says so, and blinks */
    d = &m->disp[D_VALIDATE];
    if (!pair_owns) {
    if (arming) {
        snprintf(d->label, sizeof d->label, "TEMPO");
        snprintf(d->value, sizeof d->value, m->tap_count == 0 ? "%d MS" : "TAP 2", (int)(m->dl_time_target_ms + 0.5f));
        if (m->tap_count == 0) {
            /* blinking AT THE TEMPO, in the colour of a choice being made
               (the blink says "tempo", not "on") */
            int half = (int)(m->dl_time_target_ms * 0.5f + 0.5f);
            d->led_colour = (int)TEMPO_COLOUR;
            d->led_blink = true;
            d->led_blink_ms = half < 50 ? 50 : (half > 2500 ? 2500 : half);
        } else {                            /* between the two clicks: dark */
            d->led_colour = LV2_HMI_LED_Colour_Off;
            d->led_blink = false;
            d->led_blink_ms = 0;
        }
    } else {
        if (m->sel == SLOT_AMP && m->amp_pick) {
            snprintf(d->label, sizeof d->label, "AMP");
            snprintf(d->value, sizeof d->value, "%s", amp_foot_name(m->amp_cur));
            d->led_colour = (int)AMP_COLOUR;
            d->led_blink = true; d->led_blink_ms = 0;
        } else {
            snprintf(d->label, sizeof d->label, "%s", m->sel == SLOT_AMP ? amp_foot_name(m->amp_cur) : slot_name(m->sel));
            snprintf(d->value, sizeof d->value, "%s", m->sel == SLOT_TUNER ? "START"
                     : (m->sel == SLOT_AMP ? (m->amp_on ? "ON" : "OFF")
                        : (m->sel == SLOT_REVERB ? (m->rev_on ? "ON" : "OFF")
                           : (m->fx_on[m->sel] ? "ON" : "OFF"))));
            /* the AMP slot never was in fx_on[], so the old test was false by
               construction and this light could never come on */
            d->led_colour = (m->sel == SLOT_REVERB)
                          ? (m->rev_on ? (int)REV_COLOUR : (int)LV2_HMI_LED_Colour_Off)
                          : (m->sel == SLOT_AMP)
                          ? (m->amp_on ? (int)AMP_COLOUR : (int)LV2_HMI_LED_Colour_Off)
                          : ((m->sel < N_FX && m->fx_on[m->sel]) ? (int)FX_COLOUR[m->sel] : (int)LV2_HMI_LED_Colour_Off);
            d->led_blink = false;
            d->led_blink_ms = 0;
        }
    }
    d->unit[0] = 0;
    }

    /* one layout that fits both surfaces (we cannot tell them apart when
       caps == 0): name / marks / caret, plus the bar */
    d = &m->disp[D_SELECT];
    snprintf(d->label, sizeof d->label, "%s", slot_name(m->sel));
    snprintf(d->value, sizeof d->value, "%s", marks);
    snprintf(d->unit, sizeof d->unit, "%s", caret);
    d->indicator = (float)(m->sel + 1) / (float)N_SLOT;
    d->led_colour = LV2_HMI_LED_Colour_Off;

    for (int i = 0; i < N_FX; ++i) {
        d = &m->disp[D_DRIVE + i];
        snprintf(d->label, sizeof d->label, "%s", FX_NAME[i]);
        snprintf(d->value, sizeof d->value, "%s", m->fx_on[i] ? "ON" : "OFF");
        d->unit[0] = 0;
        d->led_colour = m->fx_on[i] ? (int)FX_COLOUR[i] : (int)LV2_HMI_LED_Colour_Off;
    }

    /* the three encoders: name / value / unit, bar = the REAL value */
    if (m->sel == SLOT_TUNER && m->pair_state == PAIR_OFF) {
        /* the tuner slot owns the first three, running or not: they are its
           three bars, empty until a note is heard. Before this they fell back
           on DELAY's parameters, which is what Rémy was reading there. */
        static const char *const BAR_IDLE[3] = { "FLAT", "IN TUNE", "SHARP" };
        for (int e = 0; e < N_ENC; ++e) {
            d = &m->disp[D_ENC1 + e];
            snprintf(d->label, sizeof d->label, "%s", BAR_IDLE[e]);
            snprintf(d->value, sizeof d->value, "%s", "---|---");
            snprintf(d->unit, sizeof d->unit, "%s", "--");
            d->indicator = 0.0f;
            d->led_colour = LV2_HMI_LED_Colour_Off;
        }
        for (int i = 0; i < N_DISP; ++i) { rtrim(m->disp[i].label); rtrim(m->disp[i].value); rtrim(m->disp[i].unit); }
        if (m->hold_what == HOLD_NONE) { if (m->cpu_show) render_cpu(m); else render_cfg(m); }
        return;
    }
    for (int e = 0; e < N_ENC; ++e) {
        const ParamSpec *s = enc_spec(m, 0, e);
        d = &m->disp[D_ENC1 + e];
        snprintf(d->label, sizeof d->label, "%s", s->label);
        p_format(s, m->pval[s->port], d->value);
        snprintf(d->unit, sizeof d->unit, "%s", s->unit);
        d->indicator = p_norm(s, m->pval[s->port]);
        d->led_colour = LV2_HMI_LED_Colour_Off;
    }
    /* ---- a switch is being held: say where it is going, and how far along.
       The word sits on the line, a track of seven cells fills underneath, and
       encoder 2 lends its bar — a bar is the one widget made for this. ---- */
    if (m->hold_what != HOLD_NONE) {
        int which = D_VALIDATE;          /* only VALIDATE announces: NAV's half second is too short to read */
        Disp *dh = &m->disp[which];
        char track[8];
        int filled = (int)(m->hold_prog * 7.0f + 0.5f);
        if (filled > 7) filled = 7;
        for (int i = 0; i < 7; ++i) track[i] = (i < filled) ? '=' : '.';
        track[7] = 0;
        snprintf(dh->label, sizeof dh->label, "%s", HOLD_WORD[m->hold_what]);
        snprintf(dh->value, sizeof dh->value, "%s", track);
        dh->unit[0] = 0;
        Disp *db = &m->disp[D_ENC2];
        snprintf(db->label, sizeof db->label, "%s", HOLD_WORD[m->hold_what]);
        snprintf(db->value, sizeof db->value, "%s", track);
        db->unit[0] = 0;
        db->indicator = m->hold_prog;
    }

    for (int i = 0; i < N_DISP; ++i) { rtrim(m->disp[i].label); rtrim(m->disp[i].value); rtrim(m->disp[i].unit); }
    /* On the TUNER slot, before it is launched, the three encoders have
       nothing to say — so they carry the cost. This needs no new port to be
       connected, which is why it is the reliable route. */
    /* the hold announcement borrows encoder 2 and is transient: it wins */
    if (m->hold_what == HOLD_NONE) { if (m->cpu_show) render_cpu(m); else render_cfg(m); }
    /* the text faces follow the same grammar: page 2 comes onto encoders
       1-3, and during the cursor window encoder 1 says so */
    if (m->hold_what == HOLD_NONE && !m->cpu_show && !m->tuner_on) {
        if (m->back) {
            for (int e = 0; e < N_ENC; ++e) {
                Disp *f = &m->disp[D_ENC1 + e], *b = &m->disp[D_ENC4 + e];
                memcpy(f->label, b->label, sizeof f->label);
                memcpy(f->value, b->value, sizeof f->value);
                memcpy(f->unit, b->unit, sizeof f->unit);
                f->indicator = b->indicator;
            }
            {
                const int nx = extra_count(m), r = back_row_eff(m);
                if (nx > 0 && r >= nx && r < nx + 3) {
                    static const char *const CL[3] = { "CHAIN", "CYCLE", "LOOPER" };
                    const int on = chain_line_on(m, m->sel, r - nx);
                    static const char *const CV[3][2] = { { "OUT", "IN" }, { "HIDDEN", "SHOWN" }, { "FREE", "FOLLOW" } };
                    for (int e = 0; e < 2; ++e) {
                        Disp *f = &m->disp[D_ENC1 + e];
                        snprintf(f->label, sizeof f->label, "%s", CL[r - nx]);
                        snprintf(f->value, sizeof f->value, "%s", CV[r - nx][on]);
                        f->indicator = e ? (float)on : (float)(r + 1) / (float)(nx + 3);
                    }
                    snprintf(m->disp[D_ENC1].unit, sizeof m->disp[D_ENC1].unit, "%d/%d", r + 1, nx + 3);
                    m->disp[D_ENC2].unit[0] = 0;
                }
            }
        }
    }
}

#define SCREEN_RATE  25.0f
#define SCREEN_BURST 12.0f
static inline bool take_token(Mfx *m)
{
    if (m->budget < 1.0f) return false;
    m->budget -= 1.0f;
    return true;
}

/* one of the two drawn screens is up on the Dwarf: the firmware's own labels are hidden */
static int screen_drawn(const Mfx *m)
{
    return ms_visible(&m->scr) || ms_visible(&m->scr2);
}

static void send_led(Mfx *m, Disp *d)
{
    if (!m->hmi || !d->addr || d->no_led || !(caps_of(d) & LV2_HMI_AddressingCapability_LED)) return;
    if (!take_token(m)) return;
    if (d->c_led_blink && !d->led_blink) {
        /* brightness alone does not stop a running blink: disarm it with a
           zero time first (measured on the CV bank) */
        m->hmi->set_led_with_blink(m->hmi->handle, d->addr, LV2_HMI_LED_Colour_Off, 0, 0);
        d->c_led_blink = false;
        if (!take_token(m)) return;
    }
    if (d->led_colour == LV2_HMI_LED_Colour_Off)
        m->hmi->set_led_with_brightness(m->hmi->handle, d->addr, LV2_HMI_LED_Colour_Off,
                                        LV2_HMI_LED_Brightness_None);
    else if (d->led_blink && d->led_blink_ms > 0)
        m->hmi->set_led_with_blink(m->hmi->handle, d->addr, (LV2_HMI_LED_Colour)d->led_colour,
                                   d->led_blink_ms, d->led_blink_ms);
    else if (d->led_blink)
        m->hmi->set_led_with_blink(m->hmi->handle, d->addr, (LV2_HMI_LED_Colour)d->led_colour,
                                   LV2_HMI_LED_Blink_Fast, LV2_HMI_LED_Blink_Fast);
    else
        m->hmi->set_led_with_brightness(m->hmi->handle, d->addr, (LV2_HMI_LED_Colour)d->led_colour,
                                        LV2_HMI_LED_Brightness_High);
    d->c_led_colour = d->led_colour;
    d->c_led_blink = d->led_blink;
    d->c_led_blink_ms = d->led_blink_ms;
    d->led_dirty = false;
}

/* one write per surface per pass: send what changed since the cache */
static void send_display(Mfx *m, Disp *d)
{
    if (!m->hmi || !d->addr) return;
    const LV2_HMI_WidgetControl *h = m->hmi;
    uint32_t caps = caps_of(d);
    if (d->led_dirty || d->led_colour != d->c_led_colour || d->led_blink != d->c_led_blink ||
        d->led_blink_ms != d->c_led_blink_ms)
        send_led(m, d);
    if (m->freeze_smp) return;                /* a popup is showing: text and bars stay home */
    if (screen_drawn(m)) return;              /* a drawn screen covers it all: LEDs only */
    if ((caps & LV2_HMI_AddressingCapability_Label) && strcmp(d->label, d->c_label)) {
        if (!take_token(m)) return;
        h->set_label(h->handle, d->addr, d->label);
        strcpy(d->c_label, d->label);
    }
    if ((caps & LV2_HMI_AddressingCapability_Value) && strcmp(d->value, d->c_value)) {
        if (!take_token(m)) return;
        h->set_value(h->handle, d->addr, d->value);
        strcpy(d->c_value, d->value);
    }
    if ((caps & LV2_HMI_AddressingCapability_Unit) && strcmp(d->unit, d->c_unit)) {
        /* An emptied unit must be sent too. Skipping it left the previous
           one on screen for good — that is where the stray "DB" under TYPE
           came from: the amp's LEVEL unit, never cleared. */
        if (!take_token(m)) return;
        h->set_unit(h->handle, d->addr, d->unit[0] ? d->unit : " ");
        strcpy(d->c_unit, d->unit);
    }
    if (d->has_bar && (caps & LV2_HMI_AddressingCapability_Indicator) && d->indicator != d->c_indicator) {
        if (!take_token(m)) return;
        h->set_indicator(h->handle, d->addr, d->indicator);
        d->c_indicator = d->indicator;
    }
}

static void forget_cache(Disp *d)
{
    strcpy(d->c_label, "\x01"); strcpy(d->c_value, "\x01"); strcpy(d->c_unit, "\x01");
    d->c_indicator = -1.0f;
}

/* called from the HMI thread */
static void hmi_addressed(LV2_Handle inst, uint32_t index, LV2_HMI_Addressing addr,
                          const LV2_HMI_AddressingInfo *info)
{
    Mfx *m = (Mfx *)inst;
    for (int i = 0; i < N_DISP; ++i) {
        if (DISP_PORT[i] != index) continue;
        Disp *d = &m->disp[i];
        d->caps = info ? (uint32_t)info->caps : 0;   /* 0 = unknown = all */
        forget_cache(d);
        d->c_led_colour = -1;
        d->led_dirty = true;
        d->addr = addr;
        /* NOTHING is sent from here: this runs on the host's thread while the
           host itself may be writing to the screen's serial link, and two
           writers interleaved make an invalid command (seen in the journal
           one second after load: "serial_read_msg_until_zero failed").
           The cache is cleared, so run() paints everything — bar included,
           even at zero — at its next tick, 40 ms away. */
        m->display_dirty = true;
    }
}

static void hmi_unaddressed(LV2_Handle inst, uint32_t index)
{
    Mfx *m = (Mfx *)inst;
    for (int i = 0; i < N_DISP; ++i)
        if (DISP_PORT[i] == index) { m->disp[i].addr = NULL; m->disp[i].caps = 0; }
}

static const LV2_HMI_PluginNotification hmi_notif = { hmi_addressed, hmi_unaddressed };

/* ---------------------------------------------------------------- gestures */

/* Announce, and only repaint when the picture really moves: the bar is
   quantised to sixteenths so a 40 ms tick cannot flood the screen. */
static void set_hold(Mfx *m, int what, float prog)
{
    if (prog < 0.0f) prog = 0.0f;
    if (prog > 1.0f) prog = 1.0f;
    int a = (int)(m->hold_prog * 16.0f + 0.5f), b = (int)(prog * 16.0f + 0.5f);
    if (what != m->hold_what || a != b) {
        m->hold_what = what;
        m->hold_prog = prog;
        m->display_dirty = true;
    }
}

static void toggle_fx(Mfx *m, int fx)
{
    m->fx_on[fx] = !m->fx_on[fx];
    m->display_dirty = true;
}

static void set_fx(Mfx *m, int fx, bool on)
{
    if (m->fx_on[fx] != on) { m->fx_on[fx] = on; m->display_dirty = true; }
}

static void remap_encoders(Mfx *m);
static void push_port(Mfx *m, uint32_t index, float value);
static void tuner_close(Mfx *m);

/* the cursor only stops where there is something to do */
static bool slot_live(const Mfx *m, int s)
{
    if (s == SLOT_AMP) return m->amp_live;
    if (s == SLOT_REVERB) return m->rev_live;
    return s >= 0 && s < N_FX ? m->fx_live[s] : true;
}
static bool slot_visible(const Mfx *m, int s)
{
    if (s == SLOT_AMP) return m->amp_live && m->amp_shown;
    if (s == SLOT_REVERB) return m->rev_live && m->rev_shown;
    return s >= N_FX ? true : (m->fx_live[s] && m->fx_shown[s]);
}
static int slot_step(const Mfx *m, int from, int dir)
{
    for (int k = 0; k < N_SLOT; ++k) {
        from = (from + dir + N_SLOT) % N_SLOT;
        if (from == SLOT_TUNER && *m->port[P_TUNER_NAV] < 0.5f) continue;   /* the tuner kept out of the walk */
        if (slot_visible(m, from)) return from;
    }
    return from;
}

#include "mfx-screen.h"

static void set_sel(Mfx *m, int s)
{
    if (s < 0) s = 0;
    if (s >= N_SLOT) s = N_SLOT - 1;
    if (m->sel != s) {
        if (m->tuner_on && s != SLOT_TUNER) tuner_close(m);
        if (m->amp_pick && s != SLOT_AMP) m->amp_pick = false;
        m->sel = s;
        m->back = m->back_enc = false;                      /* another effect: its front */
        remap_encoders(m);
    }
}

/* Read a toggle-like port without knowing its source. Returns the number of
   "orders" seen this block (0 or 1): rising edge = order; falling edge =
   order only if the high state lasted latch_ms or more, which no foot does
   on a plain switch but every web button and every non-momentary
   assignment does. Updates last[] and high_since[]. */
static int gesture_edge(Mfx *m, uint32_t p, float latch_ms)
{
    float v = *m->port[p];
    int orders = 0;
    if (!m->first_run && v != m->last[p]) {
        if (v > 0.5f) { m->high_since[p] = m->now; orders = 1; }
        else {
            uint64_t dur = m->now - m->high_since[p];
            if (dur >= (uint64_t)(latch_ms * 0.001f * m->fs)) orders = 1;
        }
    }
    m->last[p] = v;
    return orders;
}

/* Ask for a popup on the addressing the musician just touched. Sent at the
   next tick AFTER the labels (a label written after a popup erases it), then
   the screen is frozen for POPUP_FREEZE_S. Body <= 11 chars or it scrolls. */
static void request_popup(Mfx *m, int disp, const char *title, const char *body)
{
    /* the drawn screen shows it too, as a banner: it is the one in view */
    snprintf(m->scr.msg_title, sizeof m->scr.msg_title, "%s", title);
    snprintf(m->scr.msg_body, sizeof m->scr.msg_body, "%s", body);
    m->scr.msg_t = MS_MSG_S;
    if (!m->hmi || !m->hmi->popup_message) return;
    if (m->hmi->size && m->hmi->size < LV2_HMI_WIDGETCONTROL_SIZE_POPUP_MESSAGE) return;
    if (!m->disp[disp].addr) return;
    m->popup_pending = true;
    m->popup_wait_ticks = 0;
    m->popup_addr = m->disp[disp].addr;
    snprintf(m->popup_title, sizeof m->popup_title, "%s", title);
    snprintf(m->popup_body, sizeof m->popup_body, "%s", body);
}

static void tempo_popup(Mfx *m, int disp)
{
    char body[12];
    snprintf(body, sizeof body, "%d MS", (int)(m->dl_time_target_ms + 0.5f));
    request_popup(m, disp, "TEMPO", body);
}

/* first click: the LED goes dark and we wait; second click: the interval is
   the tempo, shown in a popup, and the LED blinks at it again. Any further
   pair of clicks does it over. */
static void register_tap(Mfx *m)
{
    m->tap_last_activity = m->now;
    if (m->tap_count == 0) {
        m->tap_last_press = m->now;
        m->tap_count = 1;
    } else {
        uint64_t d = m->now - m->tap_last_press;
        float ms = (float)d * 1000.0f / m->fs;
        m->dl_time_target_ms = clampf(ms, 20.0f, 2000.0f);
        m->trem_sync = true;                     /* lock the tremolo on the beat */
        m->tap_count = 0;
        push_port(m, P_DL_TIME, m->dl_time_target_ms);   /* the web knob follows, the tempo is saved */
        tempo_popup(m, D_VALIDATE);
    }
    m->disp[D_VALIDATE].led_dirty = true;
    m->display_dirty = true;
}

static void set_tap_mode(Mfx *m, bool on)
{
    m->tap_mode = on;
    m->tap_count = 0;
    m->tap_last_press = 0;
    m->tap_last_activity = m->now;
    if (on) tempo_popup(m, D_NAV);
    m->disp[D_VALIDATE].led_dirty = true;
    m->display_dirty = true;
}

/* the encoders follow the pointed effect (or the pair's right-hand one);
   the reading is relative, so there is nothing to reset but the faces */
static void remap_encoders(Mfx *m)
{
    m->display_dirty = true;
}

#define PENDING_S 1.0f       /* how long a write-back is given to land */

/* Ask the host to move one of our own input ports (from run() only). */
static void push_port(Mfx *m, uint32_t index, float value)
{
    if (m->shadow[index] == value) return;
    if (!m->portreq || !m->portreq->request_change) return;   /* no feature: the host's copy goes stale */
    if (m->portreq->request_change(m->portreq->handle, index, value) == LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS) {
        m->shadow[index] = value;
        m->pending[index] = m->now + (uint64_t)(PENDING_S * m->fs);
    }
}

/* Adopt a port the host moved, unless the change is our own write landing. */
static bool adopt_port(Mfx *m, uint32_t index, float *dst)
{
    float v = *m->port[index];
    if (m->pending[index]) {
        if (v == m->shadow[index] || m->now > m->pending[index]) m->pending[index] = 0;
        m->last[index] = v;
        return false;
    }
    if (v != m->shadow[index]) { m->shadow[index] = v; *dst = v; m->last[index] = v; return true; }
    m->last[index] = v;
    return false;
}

/* Apply entry `idx` of effect `f`: push its three parameters, nothing else. */
static void apply_menu(Mfx *m, int f, int idx)
{
    if (idx <= 0 || idx >= 6 || !FX_PRESET[f][idx].name) return;
    for (int e = 0; e < N_ENC; ++e) {
        const ParamSpec *s = &FX_PARAM[f][e];
        float v = clampf(FX_PRESET[f][idx].v[e], s->lo, s->hi);
        m->pval[s->port] = v;
        push_port(m, s->port, v);
    }
    m->display_dirty = true;
}

/* A knob (or a web slider) moved by hand: the menu no longer describes what
   is playing, so it goes back to MANUEL. */
static void menu_to_manual(Mfx *m, int f)
{
    if (f == SLOT_REVERB) {
        /* the reverb's list is its own port, not in FX_MENU_PORT[]: before
           BUILD48 a reverb knob read past the end of that table (bench under
           ASan) and pushed whatever port number it found there */
        if (m->pval[P_RV_MENU] > 0.5f) {
            m->pval[P_RV_MENU] = 0.0f;
            push_port(m, P_RV_MENU, 0.0f);
            m->shadow[P_RV_MENU] = 0.0f;
            if (f == m->sel) m->display_dirty = true;
        }
        return;
    }
    if (f < 0 || f >= N_FX) return;
    if (m->menu_shown[f] == 0) return;
    m->menu_shown[f] = 0;
    push_port(m, FX_MENU_PORT[f], 0.0f);
    m->shadow[FX_MENU_PORT[f]] = 0.0f;
    if (f == m->sel) m->display_dirty = true;
}

/* --------------------------------------------------- tuner callbacks */

static void tun_set_label(void *ctx, int surf, const char *text)
{
    Mfx *m = (Mfx *)ctx;
    if (surf != TUNER_SURF_MAIN) return;
    snprintf(m->tun_needle, sizeof m->tun_needle, "%s", text);
    m->display_dirty = true;
}
static void tun_set_value(void *ctx, int surf, const char *text)
{
    Mfx *m = (Mfx *)ctx;
    if (surf != TUNER_SURF_MAIN) return;
    snprintf(m->tun_value, sizeof m->tun_value, "%s", text);
    m->display_dirty = true;
}
static void tun_set_led(void *ctx, int surf, TunerLed colour, int on_ms, int off_ms)
{
    Mfx *m = (Mfx *)ctx;
    (void)on_ms; (void)off_ms;                 /* v17 decided: nothing blinks */
    if (surf != TUNER_SURF_MAIN) return;
    int col = TUNER_LED_TO_HMI[(int)colour & 7];
    if (col != m->tun_led) { m->tun_led = col; m->display_dirty = true; }
}

static void tuner_open(Mfx *m)
{
    if (!m->tuner) return;
    m->tuner_on = true;
    m->tun_heard = false;
    m->tun_prime = 2;                /* one synthetic press: launch it already muted */
    snprintf(m->tun_needle, sizeof m->tun_needle, "---|---");
    snprintf(m->tun_value, sizeof m->tun_value, "--");
    m->tun_led = TUNER_COLOUR;
    m->display_dirty = true;
}
static void tuner_close(Mfx *m)
{
    m->tuner_on = false;
    m->display_dirty = true;
}

/* --------------------------------------------------- two-effect mode */

/* what a side of the pair may hold: an effect or the reverb, shown, and not
   the one the other side already has (the amp and the tuner are not pedals
   you stamp on in a song) */
static bool pair_can_hold(const Mfx *m, int s, int other)
{
    return (s < N_FX || s == SLOT_REVERB) && s != other && slot_visible(m, s);
}
static int pair_next(const Mfx *m, int from, int other)
{
    int s = from;
    for (int k = 0; k <= N_FX + 2; ++k) {
        s = slot_step(m, s, +1);
        if (pair_can_hold(m, s, other)) return s;
    }
    return from;
}
/* The mode opens on the last pair locked. The first time there is none: it
   opens on the choice, with the effect shown and the one after it. */
static void pair_open(Mfx *m)
{
    m->pair_saved_sel = m->sel;
    if (m->pair_known && m->pair_known_nav != m->pair_known_val
        && pair_can_hold(m, m->pair_known_nav, -1) && pair_can_hold(m, m->pair_known_val, -1)) {
        m->pair_state = PAIR_LIVE;
        m->pair_nav = m->pair_known_nav;
        m->pair_val = m->pair_known_val;
        m->pair_last = m->pair_nav;                /* the encoders: switch 1's effect */
    } else {
        m->pair_nav = pair_can_hold(m, m->sel, -1) ? m->sel : pair_next(m, m->sel, -1);
        m->pair_val = pair_next(m, m->pair_nav, m->pair_nav);
        m->pair_last = m->pair_nav;
        m->pair_state = PAIR_CHOOSE;
    }
    m->display_dirty = true;
}
static void pair_lock(Mfx *m)
{
    m->pair_state = PAIR_LIVE;
    m->pair_known = true;
    m->pair_known_nav = m->pair_nav;
    m->pair_known_val = m->pair_val;
    m->pair_last = m->pair_nav;
    m->display_dirty = true;
}
static void pair_close(Mfx *m)
{
    /* opened from one of its two effects: back on the one last played;
       opened from anywhere else, that place is found again */
    const bool from_inside = m->pair_saved_sel == m->pair_nav || m->pair_saved_sel == m->pair_val;
    if (m->pair_state == PAIR_LIVE && from_inside) set_sel(m, m->pair_last);
    else if (m->pair_state != PAIR_OFF) set_sel(m, m->pair_saved_sel);
    m->pair_state = PAIR_OFF;
    m->pair_hold_nav = m->pair_hold_val = 0.0f;
    m->display_dirty = true;
}

/* Change amp: the slot of the amp that is playing is already the truth (it
   is kept up to date as the knobs move), so there is nothing to save first —
   we only push the new amp's six values into the ports, which is what makes
   the web knobs follow. */
/* Whatever moves one of the amp's six values — an encoder, a web knob —
   lands in the slot of the amp that is playing. The slot is therefore always
   up to date, and changing amp has nothing to save first. */
static void amp_store(Mfx *m, uint32_t port, float v)
{
    for (int k = 0; k < AMP_SET_N; ++k)
        if (AMP_SET_PORT[k] == port) { m->amp_set[m->amp_cur][k] = v; return; }
}

static void amp_goto(Mfx *m, int v)
{
    if (v < 0) v = 0;
    if (v >= AMP_N) v = AMP_N - 1;
    m->amp_cur = v;
    for (int k = 0; k < AMP_SET_N; ++k) {
        const uint32_t p = AMP_SET_PORT[k];
        const float val = m->amp_set[m->amp_cur][k];
        m->pval[p] = val;
        push_port(m, p, val);
    }
    m->pval[P_AMP_VOICE] = (float)m->amp_cur;
    push_port(m, P_AMP_VOICE, (float)m->amp_cur);
    m->display_dirty = true;
}

static void amp_next(Mfx *m)
{
    m->amp_cur = amp_walk(m->amp_cur, +1);
    /* the choice made at the foot must reach the port too, or the pedalboard
       has nothing to save and the next start is FENDER again */
    m->pval[P_AMP_VOICE] = (float)m->amp_cur;
    push_port(m, P_AMP_VOICE, (float)m->amp_cur);
    for (int k = 0; k < AMP_SET_N; ++k) {
        const uint32_t p = AMP_SET_PORT[k];
        const float v = m->amp_set[m->amp_cur][k];
        /* our own working value FIRST: asking the host to move the port is a
           request it may ignore or answer late, and until it landed the
           encoder would go on editing the previous amp's value and write it
           into the new amp's slot — which is why MASTER looked shared */
        m->pval[p] = v;
        push_port(m, p, v);
    }
    request_popup(m, D_VALIDATE, "AMP", amp_voice_name(m->amp_cur));
    m->display_dirty = true;
}

/* THE fix for "the encoders do nothing on the amp": the display pointed at
   AMP_PARAM while the detent reader still wrote into FX_PARAM, where the amp
   slot fell back on DELAY. One function now answers for both. */
static const ParamSpec *enc_spec(const Mfx *m, int page, int e)
{
    (void)page;
    /* the pair's last pressed slot may now be the amp or the reverb */
    const int s = m->pair_state == PAIR_LIVE ? m->pair_last : m->sel;
    if (s == SLOT_AMP)    return &AMP_PARAM[e];
    if (s == SLOT_REVERB) return &REV_PARAM[e];
    const int fx = s >= N_FX ? FX_DELAY : s;
    return &FX_PARAM[fx][e];
}

static void amp_store(Mfx *m, uint32_t port, float v);

/* Every port an encoder can reach, page 1 and page 2 alike. Before this only
   the page-1 triples were mirrored, so a page-2 setting read a slot that was
   never filled: value zero, empty bar, and editing started from zero. */
static void mirror_ports(Mfx *m)
{
    for (int f = 0; f < N_FX; ++f)
        for (int e = 0; e < EXTRA_MAX && FX_EXTRA[f][e].label; ++e) {
            const uint32_t p = FX_EXTRA[f][e].port;
            m->pval[p] = *m->port[p];
            m->shadow[p] = m->last[p] = *m->port[p];
        }
    for (int e = 0; e < EXTRA_MAX && AMP_EXTRA[e].label; ++e) {
        const uint32_t p = AMP_EXTRA[e].port;
        m->pval[p] = *m->port[p];
        m->shadow[p] = m->last[p] = *m->port[p];
    }
    for (int e = 0; e < EXTRA_MAX && REV_EXTRA[e].label; ++e) {
        const uint32_t p = REV_EXTRA[e].port;
        m->pval[p] = *m->port[p]; m->shadow[p] = m->last[p] = *m->port[p];
    }
    for (int e = 0; e < N_ENC; ++e) {
        const uint32_t p = REV_PARAM[e].port;
        m->pval[p] = *m->port[p]; m->shadow[p] = m->last[p] = *m->port[p];
    }
}

static void rev_apply(Mfx *m, int idx);
static void apply_image(Mfx *m);

static int menu_index(uint32_t port)
{
    for (int f = 0; f < N_FX; ++f) if (FX_MENU_PORT[f] == port) return f;
    return -1;
}

/* the same ports, adopted when a hand moves them on the web page. The sound
   lists keep their own loop, so they are skipped here — otherwise this would
   swallow the change and the list would never be applied. */
static void adopt_extras(Mfx *m)
{
    for (int f = 0; f < N_FX; ++f)
        for (int e = 0; e < EXTRA_MAX && FX_EXTRA[f][e].label; ++e) {
            const uint32_t p = FX_EXTRA[f][e].port;
            if (menu_index(p) >= 0) continue;
            float av;
            if (adopt_port(m, p, &av)) { m->pval[p] = av; amp_store(m, p, av); m->display_dirty = true; }
        }
    for (int e = 0; e < EXTRA_MAX && AMP_EXTRA[e].label; ++e) {
        const uint32_t p = AMP_EXTRA[e].port;
        float av;
        if (adopt_port(m, p, &av)) { m->pval[p] = av; amp_store(m, p, av); m->display_dirty = true; }
    }
    for (int e = 0; e < EXTRA_MAX && REV_EXTRA[e].label; ++e) {
        const uint32_t p = REV_EXTRA[e].port; float av;
        if (adopt_port(m, p, &av)) {
            m->pval[p] = av; m->display_dirty = true;
            if (p == P_RV_MENU) rev_apply(m, (int)(av + 0.5f));      /* picked on the web */
        }
    }
    for (int e = 0; e < N_ENC; ++e) {
        const uint32_t p = REV_PARAM[e].port; float av;
        if (adopt_port(m, p, &av)) { m->pval[p] = av; m->display_dirty = true; }
    }
    /* the web switch: its level is the state. What a foot did to the reverb
       in the last block goes back to it here, so one block after the other
       buttons (as measured on the B77). */
    {   float rv = *m->port[P_RV_ON];
        if (rv != m->last[P_RV_ON]) { m->last[P_RV_ON] = rv; m->rev_on = rv > 0.5f; m->display_dirty = true; }
        else if (m->now > 0) { m->shadow[P_RV_ON] = rv; push_port(m, P_RV_ON, m->rev_on ? 1.0f : 0.0f); } }
    /* BUILD71: the amp has its switch too, read the same way: its level is the state */
    {   float av = *m->port[P_AMP_ON];
        if (av != m->last[P_AMP_ON]) { m->last[P_AMP_ON] = av; m->amp_on = av > 0.5f; m->display_dirty = true; } }
}

static void amp_goto(Mfx *m, int v);



/* ---- scenes (BUILD56): what is on, the amp, the tempo. Kept in ports, so
   the pedalboard saves them with everything else. ---- */
static void scene_save(Mfx *m, int k)
{
    if (k < 0 || k >= N_SCENE) return;
    int mask = 512;
    for (int i = 0; i < N_FX; ++i) if (m->fx_on[i]) mask |= 1 << i;
    if (m->amp_on) mask |= 1 << 7;
    if (m->rev_on) mask |= 1 << 8;
    m->pval[P_SCENE_MASK0 + k] = (float)mask;
    m->pval[P_SCENE_AMP0 + k] = (float)m->amp_cur;
    m->pval[P_SCENE_TEMPO0 + k] = m->dl_time_target_ms;
    push_port(m, P_SCENE_MASK0 + k, (float)mask);
    push_port(m, P_SCENE_AMP0 + k, (float)m->amp_cur);
    push_port(m, P_SCENE_TEMPO0 + k, m->dl_time_target_ms);
    m->scene_cur = k + 1;
    char b[12]; snprintf(b, sizeof b, "%d SAVED", k + 1);
    request_popup(m, D_NAV, "SCENE", b);
    m->display_dirty = true;
}
static bool scene_stored(const Mfx *m, int k)
{
    return k >= 0 && k < N_SCENE && m->pval[P_SCENE_MASK0 + k] >= 511.5f;
}
static void scene_load(Mfx *m, int k)
{
    char b[12];
    if (!scene_stored(m, k)) { snprintf(b, sizeof b, "%d EMPTY", k + 1); request_popup(m, D_NAV, "SCENE", b); return; }
    const int mask = (int)(m->pval[P_SCENE_MASK0 + k] + 0.5f);
    for (int i = 0; i < N_FX; ++i) set_fx(m, i, (mask >> i) & 1);
    m->amp_on = (mask >> 7) & 1;
    m->rev_on = (mask >> 8) & 1;
    const int a = (int)(m->pval[P_SCENE_AMP0 + k] + 0.5f);
    if (a >= 0 && a < AMP_N && a != m->amp_cur) amp_goto(m, a);
    const float t = m->pval[P_SCENE_TEMPO0 + k];
    if (t >= 20.0f && t <= 2000.0f && t != m->dl_time_target_ms) {
        m->dl_time_target_ms = t; m->trem_sync = true;
        push_port(m, P_DL_TIME, t);
    }
    m->scene_cur = k + 1;
    if (m->scene_name[k][0]) snprintf(b, sizeof b, "%s", m->scene_name[k]);   /* by its name when it has one */
    else snprintf(b, sizeof b, "%d", k + 1);
    request_popup(m, D_NAV, "SCENE", b);
    m->display_dirty = true;
    for (int i = 0; i < N_DISP; ++i) m->disp[i].led_dirty = true;
}
/* where "save what plays now" goes: the scene in hand, else the first free one */
#define SCENE_SAVE_MS 1000.0f
static int scene_to_fill(const Mfx *m)
{
    if (m->scene_cur > 0) return m->scene_cur - 1;
    for (int k = 0; k < N_SCENE; ++k) if (!scene_stored(m, k)) return k;
    return 0;
}
static void scene_next(Mfx *m)
{
    for (int j = 1; j <= N_SCENE; ++j) {
        const int k = (m->scene_cur + j - 1) % N_SCENE;       /* scene_cur is 1-based: the one after */
        if (scene_stored(m, k)) { scene_load(m, k); return; }
    }
    request_popup(m, D_NAV, "SCENE", "NONE SAVED");
}

/* ---- the names of the scenes, written on the pedal: encoder 2 moves along
   the eight letters, encoder 3 turns the one under the cursor ---- */
static const char SCENE_LETTERS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
#define SCENE_LETTER_N ((int)sizeof(SCENE_LETTERS) - 1)

static void scene_name_open(Mfx *m)
{
    const char *have = m->scene_name[m->scn_row];
    int n = (int)strlen(have);
    for (int i = 0; i < SCENE_NAME_N; ++i) m->scn_draft[i] = i < n ? have[i] : ' ';
    m->scn_draft[SCENE_NAME_N] = 0;
    m->scn_cursor = 0;
    m->scn_edit = true;
    m->display_dirty = true;
}
static void scene_name_keep(Mfx *m)
{
    int n = SCENE_NAME_N;
    while (n > 0 && m->scn_draft[n - 1] == ' ') --n;        /* the blanks at the end are not letters */
    memcpy(m->scene_name[m->scn_row], m->scn_draft, (size_t)n);
    m->scene_name[m->scn_row][n] = 0;
    m->scn_edit = false;
    request_popup(m, D_NAV, "SCENE", n ? m->scene_name[m->scn_row] : "NO NAME");
    m->display_dirty = true;
}
/* an encoder turned while the scenes are on screen */
static void scenes_turn(Mfx *m, int encoder, int steps)
{
    if (m->scn_edit) {
        if (encoder == 1) {
            m->scn_cursor += steps;
            if (m->scn_cursor < 0) m->scn_cursor = 0;
            if (m->scn_cursor > SCN_AT_CANCEL) m->scn_cursor = SCN_AT_CANCEL;
        } else if (encoder == 2 && m->scn_cursor == SCN_AT_OK) {
            scene_name_keep(m);                             /* on a box, the third encoder presses it */
        } else if (encoder == 2 && m->scn_cursor == SCN_AT_CANCEL) {
            m->scn_edit = false;
        } else if (encoder == 2) {
            const char *at = strchr(SCENE_LETTERS, m->scn_draft[m->scn_cursor]);
            int k = at ? (int)(at - SCENE_LETTERS) : 0;
            k = ((k + steps) % SCENE_LETTER_N + SCENE_LETTER_N) % SCENE_LETTER_N;
            m->scn_draft[m->scn_cursor] = SCENE_LETTERS[k];
        }
    } else if (encoder == 0) {
        m->scn_row = ((m->scn_row + steps) % N_SCENE + N_SCENE) % N_SCENE;
    } else if (encoder == 2) {
        scene_name_open(m);
    }
    m->display_dirty = true;
}

static uint32_t chain_port(int s)
{
    if (s >= 0 && s < N_FX) return (uint32_t)(P_CHON_DRIVE + s);
    if (s == SLOT_AMP) return P_CHON_AMP;
    if (s == SLOT_REVERB) return P_CHON_REV;
    return 0;
}
/* the flags follow the ports, every block: one truth, read by everything */
static void chain_derive(Mfx *m)
{
    (void)m;   /* the chain state is held by the plugin itself since BUILD42 */
}
/* the pedal side: write the port too, so the web switch follows */
static void chain_set(Mfx *m, int s, bool live, bool shown)
{
    const uint32_t p = chain_port(s);
    if (!p) return;
#ifdef MFX_ACOUSTIC
    if (s == FX_FUZZ) return;                /* it does not exist on this one */
#endif
    if (s == SLOT_AMP)         { m->amp_live = live; m->amp_shown = shown; }
    else if (s == SLOT_REVERB) { m->rev_live = live; m->rev_shown = shown; }
    else if (s >= 0 && s < N_FX) {
        m->fx_live[s] = live; m->fx_shown[s] = shown;
        /* the crossfade target follows fx_live in run(), nothing more to do */
    }
    if (!slot_visible(m, m->sel) && m->pair_state == PAIR_OFF && !m->back) set_sel(m, slot_step(m, m->sel, +1));
    chain_derive(m);
    m->display_dirty = true;
}

/* A pair is two SLOTS, not two effects: since the amp and the reverb joined
   the cycle, a pair of DRIVE + AMPLI or DELAY + REVERB was refused in silence
   and POSER 2 blinked for ever. The tuner alone cannot be paired. */
static bool slot_on(const Mfx *m, int s)
{
    if (s == SLOT_AMP) return m->amp_on;
    if (s == SLOT_REVERB) return m->rev_on;
    return s >= 0 && s < N_FX && m->fx_on[s];
}
static int slot_colour(int s)
{
    if (s == SLOT_AMP) return (int)AMP_COLOUR;
    if (s == SLOT_REVERB) return (int)REV_COLOUR;
    return s >= 0 && s < N_FX ? (int)FX_COLOUR[s] : (int)TUNER_COLOUR;
}
static void toggle_fx(Mfx *m, int i);
static void slot_toggle(Mfx *m, int s)
{
    if (s == SLOT_AMP) m->amp_on = !m->amp_on;
    else if (s == SLOT_REVERB) m->rev_on = !m->rev_on;
    else if (s >= 0 && s < N_FX) toggle_fx(m, s);
    m->display_dirty = true;
}



static void rev_apply(Mfx *m, int idx)
{
    if (idx <= 0 || idx > 6) return;
    static const uint32_t P4[4] = { P_RV_DECAY, P_RV_DAMPING, P_RV_MIX, P_RV_TONE };
    for (int k = 0; k < 4; ++k) {
        m->pval[P4[k]] = REV_PRESET[idx][k];
        push_port(m, P4[k], REV_PRESET[idx][k]);
    }
    m->display_dirty = true;
}

/* A footswitch of the pedal has two ports, one for each page of the Dwarf
   (a port takes only one footswitch): down when either is. */
static float foot_port(const Mfx *m, uint32_t first, uint32_t second)
{
    const float a = *m->port[first], b = *m->port[second];
    if (m->web_foot_left[first == P_NAV ? 0 : 1]) return 1.0f; /* a click on the web page */
    return a > b ? a : b;
}

/* one fine setting turned by an encoder of the second page, by so many detents */
static void extra_turn(Mfx *m, int e, const ParamSpec *xs, int dir, int detents)
{
    int n2 = detents;
    uint64_t since2 = m->now - m->enc_last_detent[e];
    if (xs->accel && since2 < (uint64_t)(FAST_MS * 0.001f * m->fs)) n2 *= FAST_MULT;
    m->enc_last_detent[e] = m->now;
    if (xs->port == P_AMP_VOICE) {
        int v = (int)(m->pval[P_AMP_VOICE] + 0.5f);
        for (int s = 0; s < n2; ++s) v = amp_walk(v, dir);
        m->pval[P_AMP_VOICE] = (float)v;
    } else {
        m->pval[xs->port] = p_step(xs, m->pval[xs->port], dir * n2);
    }
    const int mi = menu_index(xs->port);
    if (mi >= 0) {
        const int idx = (int)(m->pval[xs->port] + 0.5f);
        m->menu_shown[mi] = idx;
        apply_menu(m, mi, idx);
    }
    if (xs->port == P_RV_MENU) rev_apply(m, (int)(m->pval[P_RV_MENU] + 0.5f));
    if (xs->port == P_AMP_VOICE) {
        /* the amp list is the same list as the foot's:
           picking here must carry its own settings too */
        const int want = (int)(m->pval[P_AMP_VOICE] + 0.5f);
        if (want != m->amp_cur) amp_goto(m, want);
    }
    amp_store(m, xs->port, m->pval[xs->port]);
    push_port(m, xs->port, m->pval[xs->port]);
}

/* An encoder moved by `n` detents, `dir` = +1 or -1. e: 0-2 the first page,
   3-5 the second. The Dwarf's encoders and the web page's come through here. */
static void encoder_turned(Mfx *m, int e, int dir, int n, int enc_fx)
{
    const int slot = e % N_ENC;
    /* does this encoder work a list (pick a line, set it)? Those of the first
       page do on a back that was asked for; those of the second do when the
       effect has more fine settings than they are. Decided on what was true
       before this detent. */
    const int list = e < N_ENC ? (m->back && !m->back_enc)
                               : (extra_count(m) > N_ENC && m->sel != SLOT_TUNER);
    if (m->scn_open && e < N_ENC) {            /* the scenes take the three encoders */
        m->scn_idle = SCN_IDLE_S;
        scenes_turn(m, slot, dir);                 /* one step a move, however fast the hand */
        return;
    }
    if (e >= N_ENC && !list) {
        /* three fine settings or fewer: one encoder each, no picking */
        const int nx = extra_count(m);
        m->on_page2 = true;
        if (nx > 0 && m->sel != SLOT_TUNER) {
            int idx = slot;
            if (nx > m->back_row[m->sel]) idx += (m->back_row[m->sel] / N_ENC) * N_ENC;
            if (nx > idx) {
                m->back_row[m->sel] = idx;
                m->extra_sel_of[m->sel] = idx;
                extra_turn(m, e, extra_at(m, idx), dir, n);
            }
            if (!m->back && !m->scr2_seen) m->back = m->back_enc = true;   /* with no second screen, the pedal shows its back */
        }
        m->display_dirty = true;
        return;
    }
    if (e >= N_ENC) {
        m->on_page2 = true;
        if (!m->back && !m->scr2_seen) m->back = m->back_enc = true;
    } else {
        /* a hand back on the first page: the back that came by itself goes */
        if (m->back && m->back_enc) { m->back = m->back_enc = false; m->display_dirty = true; }
        if (m->on_page2) { m->on_page2 = false; m->display_dirty = true; }
    }
    if (list) {
        /* encoder 4 picks, 5 sets, 6 takes in or out of the chain */
        const int nx = extra_count(m);
        const int brow = back_row_eff(m);
        if (m->back && nx > 0 && slot == 0) {
            const int tot = nx + 3;
            int r = (brow + dir + tot) % tot;
            m->back_row[m->sel] = r;
            if (r < nx) m->extra_sel_of[m->sel] = r;
        } else if (m->back && nx > 0 && slot == 1 && brow >= nx && brow < nx + 3) {
            /* a chain line: CHAIN in / out, CYCLE shown / hidden, LOOPER follow / free */
            const int sl = m->sel;
            const bool live = slot_live(m, sl), shown = slot_visible(m, sl);
            if (brow == nx)          chain_set(m, sl, dir > 0, shown || dir > 0);
            else if (brow == nx + 1) chain_set(m, sl, live, dir > 0);
            else if (sl <= N_FX + 1) {
                const uint32_t fp = P_FOLLOW0 + (uint32_t)sl;
                push_port(m, fp, dir > 0 ? 1.0f : 0.0f);
                m->follow_shown[sl] = dir > 0 ? 2 : 1;      /* shown at once, before the host echoes */
            }
        } else
        if (slot == 0) {
            if (nx > 0) m->extra_sel_of[m->sel] = (m->extra_sel_of[m->sel] + dir + nx) % nx;
            else {
                m->cfg_fx = (m->cfg_fx + dir + HUB_N) % HUB_N;
#ifdef MFX_ACOUSTIC
                if (m->cfg_fx == FX_FUZZ) m->cfg_fx = (m->cfg_fx + dir + HUB_N) % HUB_N;
#endif
            }
        } else if (slot == 1) {
            if (nx > 0) {
                extra_turn(m, e, extra_at(m, m->extra_sel_of[m->sel] % nx), dir, n);
            } else if (m->cfg_fx >= N_FX + 2) {
                scene_save(m, m->cfg_fx - (N_FX + 2));          /* a scene row: encoder 2 stores */
            } else {
                const int cs = m->cfg_fx;
                chain_set(m, cs, slot_live(m, cs), dir > 0);    /* masked or not */
            }
        } else if (nx == 0 && m->cfg_fx >= N_FX + 2) {
            scene_load(m, m->cfg_fx - (N_FX + 2));              /* encoder 3 recalls */
        } else {
            /* encoder 6: the slot pointed at (the amp and the
               reverb too — it used to switch the amp ON/OFF here,
               which was another job entirely) */
            const int t = (m->sel < SLOT_TUNER && nx > 0) ? m->sel : m->cfg_fx;
            const bool shown = t == SLOT_AMP ? m->amp_shown : t == SLOT_REVERB ? m->rev_shown
                             : (t >= 0 && t < N_FX ? m->fx_shown[t] : true);
            chain_set(m, t, dir > 0, shown || dir > 0);   /* putting it back shows it */
        }
        if (!slot_visible(m, m->sel) && !m->back) set_sel(m, slot_step(m, m->sel, +1));   /* on its back, a hidden effect stays in hand */
        m->display_dirty = true;
        return;
    }
    const ParamSpec *s = enc_spec(m, 0, slot);
    uint64_t since = m->now - m->enc_last_detent[e];
    if (s->accel && since < (uint64_t)(FAST_MS * 0.001f * m->fs)) n *= FAST_MULT;
    m->enc_last_detent[e] = m->now;
    m->pval[s->port] = p_step(s, m->pval[s->port], dir * n);
    amp_store(m, s->port, m->pval[s->port]);   /* the amp's own slot stays the truth */
    push_port(m, s->port, m->pval[s->port]);   /* the web knob turns, the value is saved */
    if (m->sel != SLOT_AMP) menu_to_manual(m, enc_fx);
    m->display_dirty = true;
}

#define WEB_CLICK_S     0.06f      /* a click on the page: the switch down this long */
#define WEB_DETENT      0.025f     /* 40 detents for the knob's whole travel */
#define WEB_REST_S      0.4        /* still for this long: it rests */
#define WEB_NEAR_END    0.1f       /* closer than this to an end: back to the middle */
#define WEB_WAIT_S      1.0        /* our recentring is given this long to come back by the port */

/* the web page's feet: ANY change of the port is a short press of the switch
   (a second change during the click makes it last from there) */
static void web_feet(Mfx *m, uint32_t nframes)
{
    static const uint32_t PORT[2] = { P_WEB_NAV, P_WEB_VALIDATE };
    const uint32_t click = (uint32_t)(m->fs * WEB_CLICK_S);
    for (int k = 0; k < 2; ++k) {
        const float v = *m->port[PORT[k]];
        if (v != m->web_foot_last[k]) { m->web_foot_last[k] = v; m->web_foot_left[k] = click; }
        else m->web_foot_left[k] = nframes >= m->web_foot_left[k] ? 0 : m->web_foot_left[k] - nframes;
    }
}

/* The web page's encoders. The knob of the page is an absolute port; its
   travel is counted in detents and handed to the encoder of the Dwarf it
   stands for, by moving what that encoder "read last": the reader below then
   sees a hand turning it, and everything an encoder does follows. A knob left
   near an end is sent back to the middle once it rests. */
static void web_encoders(Mfx *m, uint32_t nframes)
{
    for (int e = 0; e < N_ENC; ++e) {
        const uint32_t p = P_WEB_ENC1 + (uint32_t)e;
        const float v = clampf(*m->port[p], 0.0f, 1.0f);
        if (m->first_run) { m->web_enc_last[e] = v; continue; }
        if (m->web_enc_wait[e] > 0.0) {                     /* our own recentring is on its way to the port */
            const float off = v > 0.5f ? v - 0.5f : 0.5f - v;
            double left = 0.0;
            if (!(off < 0.0001f)) left = m->web_enc_wait[e] - (double)nframes / (double)m->fs;
            if (left > 0.0) { m->web_enc_wait[e] = left; continue; }
            m->web_enc_wait[e] = 0.0;
            m->web_enc_acc[e] = 0.0f;
            m->web_enc_last[e] = v;
            continue;
        }
        if (v != m->web_enc_last[e]) {
            m->web_enc_acc[e] += v - m->web_enc_last[e];
            m->web_enc_last[e] = v;
            m->web_enc_still[e] = 0.0;
        } else m->web_enc_still[e] += (double)nframes / (double)m->fs;
        int n = (int)(m->web_enc_acc[e] / WEB_DETENT + (m->web_enc_acc[e] < 0.0f ? -0.001f : 0.001f));
        if (n > MAX_DETENTS) n = MAX_DETENTS;
        if (n < -MAX_DETENTS) n = -MAX_DETENTS;
        if (n != 0) {
            const uint32_t ep = DISP_PORT[D_ENC1 + e];
            const float ev = clampf(*m->port[ep], 0.0f, 1.0f);
            float was = ev - m->enc_notch[e] * (float)n;
            if (was == ev) was = ev - (n <= 0 ? -0.0001f : 0.0001f);
            m->web_enc_acc[e] -= (float)n * WEB_DETENT;
            m->last[ep] = was;
        }
        if (m->web_enc_still[e] > WEB_REST_S && (v < WEB_NEAR_END || v > 1.0f - WEB_NEAR_END)) {
            m->shadow[p] = v;
            push_port(m, p, 0.5f);
            m->web_enc_wait[e] = WEB_WAIT_S;
            m->web_enc_acc[e] = 0.0f;
        }
    }
}

static void read_controls(Mfx *m, uint32_t nframes)
{
    float v;

    web_feet(m, nframes);
    web_encoders(m, nframes);

    /* ---- delay time: adopted only when the port CHANGES ---- */
    if (m->first_run) {
        m->dl_time_target_ms = clampf(*m->port[P_DL_TIME], 20.0f, 2000.0f);
        m->shadow[P_DL_TIME] = m->last[P_DL_TIME] = *m->port[P_DL_TIME];
    } else {
        float t;
        if (adopt_port(m, P_DL_TIME, &t)) m->dl_time_target_ms = clampf(t, 20.0f, 2000.0f);
    }

    /* ---- NAV ---- */
    v = foot_port(m, P_NAV, P_NAV2);
    const bool nav_moved = !m->first_run && v != m->last[P_NAV];
    if (nav_moved) {
        if (v > 0.5f) {                                    /* press */
            m->nav_held = true; m->nav_hold_fired = false;
            m->nav_press_time = m->now;
            m->on_page2 = false;                     /* back on the first footswitch page */
            m->nav_consumed = false;
            m->nav_press_was_tempo = false;
            if (m->tuner_on) {                              /* any press leaves the tuner */
                tuner_close(m); m->nav_consumed = true;
            } else if (m->tap_mode) {
                set_tap_mode(m, false);                     /* the back closes, NAV goes on as NAV */
                m->back = m->back_enc = false;
                m->nav_press_was_tempo = has_tempo(m->sel);
            } else if (m->amp_pick) {
                /* picking an amp: NAV validates and stays on the amp, the same
                   grammar as the tempo — it used to step to the next slot */
                m->amp_pick = false;
                request_popup(m, D_NAV, "AMP", amp_foot_name(m->amp_cur));
                m->nav_consumed = true;
                m->display_dirty = true;
            } else {
                /* nothing is decided at the press any more: the release
                   tells next from previous (BUILD11) */
                m->nav_press_was_tempo = has_tempo(m->sel);
            }
            m->disp[D_NAV].led_dirty = true;
        } else {                                            /* release */
            m->nav_held = false;
            m->nav_stage = 0; m->nav_prog = 0.0f;
            m->scn_by_press = false;
            m->pair_hold_nav = 0.0f;
            uint64_t dur = m->now - m->nav_press_time;
            bool long_press = dur >= (uint64_t)(LONG_MS * 0.001f * m->fs);
            if (m->nav_consumed || m->nav_hold_fired) {
                /* the press already did its work while held */
            } else if (m->pair_state == PAIR_LIVE) {
                slot_toggle(m, m->pair_nav); m->pair_last = m->pair_nav;
            } else if (m->pair_state == PAIR_CHOOSE) {
                m->pair_nav = pair_next(m, m->pair_nav, m->pair_val);
                m->display_dirty = true;
            } else if (dur >= (uint64_t)(NAV_LATCH_MS * 0.001f * m->fs)) {
                set_sel(m, slot_step(m, m->sel, +1));          /* latched source: click-off steps too */
            } else if (m->scn_open) {
                if (m->scn_edit) m->scn_edit = false;      /* writing a name: CANCEL */
                else {
                    /* the next line, or the one before after a long press */
                    const int row = m->scn_row < 0 ? (long_press ? 0 : -1) : m->scn_row;
                    m->scn_row = (row + (long_press ? -1 : 1)) & (N_SCENE - 1);
                }
                m->scn_idle = SCN_IDLE_S;
                m->display_dirty = true;
            } else if (!long_press) {
                set_sel(m, slot_step(m, m->sel, +1));      /* short: next */
                m->back = m->back_enc = false;
                m->display_dirty = true;
            } else {
                set_sel(m, slot_step(m, m->sel, -1));      /* held half a second, let go before two: previous */
                m->display_dirty = true;
            }
            m->disp[D_NAV].led_dirty = true;
        }
    }
    m->last[P_NAV] = v;
    /* NAV kept down: past half a second it means "previous" (done at the
       release), and at two seconds it opens the scenes instead - or closes
       them. The cell fills meanwhile, a twentieth at a time. */
    if (m->nav_held && !m->nav_hold_fired && !m->nav_consumed && m->pair_state == PAIR_OFF && (m->first_run || !nav_moved)) {
        const float held = (float)(m->now + nframes - m->nav_press_time);
        if (m->fs + m->fs <= held) {
            if (m->nav_stage != 2 || (int)(m->nav_prog * 20.0f)) m->display_dirty = true;
            m->nav_stage = 2; m->nav_prog = 0.0f;
            m->nav_hold_fired = true;
            if (m->scn_open) m->scn_open = false;           /* the same hold closes them */
            else {
                m->scn_by_press = true;
                m->scn_edit = false;
                m->scn_idle = SCN_IDLE_S;
                m->scn_row = (m->scene_cur > 0 ? m->scene_cur : 1) - 1;
                m->scn_open = true;
            }
            m->display_dirty = true;
        } else if (m->fs * 0.5f <= held) {
            const float prog = (held - m->fs * 0.5f) / (m->fs + m->fs - m->fs * 0.5f);
            if (m->nav_stage != 1 || (int)(prog * 20.0f) != (int)(m->nav_prog * 20.0f)) m->display_dirty = true;
            m->nav_stage = 1; m->nav_prog = prog;
        } else {
            if (m->nav_stage != 0 || (int)(m->nav_prog * 20.0f)) m->display_dirty = true;
            m->nav_stage = 0; m->nav_prog = 0.0f;
        }
    } else if ((nav_moved || !m->nav_held) && m->scn_open && !m->scn_edit) {
        /* nothing asked of the scenes for a while: the page goes */
        m->scn_idle -= (float)nframes / m->fs;
        if (m->scn_idle <= 0.0f) { m->scn_open = false; m->display_dirty = true; }
    }
    /* the pair: switch 1 held locks the choice (either switch does), and gives
       it back once locked. Its cell fills while the foot stays down: the
       screen is drawn again at each twentieth of the way. */
    if (m->nav_held && !m->nav_hold_fired && !m->nav_consumed && m->pair_state != PAIR_OFF) {
        const float prog = (float)(m->now + nframes - m->nav_press_time) / (AMP_LONG_MS * 0.001f * m->fs);
        if ((int)(prog * 20.0f) != (int)(m->pair_hold_nav * 20.0f)) m->display_dirty = true;
        if (prog >= 1.0f) {
            m->nav_hold_fired = true;
            m->pair_hold_nav = 0.0f;
            if (m->pair_state == PAIR_CHOOSE) { pair_lock(m); request_popup(m, D_VALIDATE, "PAIR", "LOCKED"); }
            else { m->pair_state = PAIR_CHOOSE; request_popup(m, D_NAV, "PAIR", "CHOOSE"); }
            m->display_dirty = true;
        } else m->pair_hold_nav = prog;
    }
    if (m->tap_mode && (m->now - m->tap_last_activity) > (uint64_t)(TAP_SAFETY_S * m->fs))
        set_tap_mode(m, false);

    /* ---- the looper's cut (BUILD51) ----
       One wire from the looper (its FX2, say). Rising: every slot that
       follows it is remembered and switched off. Falling: each comes back as
       it was. An effect switched on by foot during the cut stays on. The
       follow switches choose who obeys: the amp does not, by default. */
    {
        const float c = *m->port[P_LOOP_CUT];
        for (int k = 0; k <= N_FX + 1; ++k) {
            const bool follow = *m->port[P_FOLLOW0 + k] > 0.5f;
            if (m->follow_shown[k] && (m->follow_shown[k] == 2) == follow) m->follow_shown[k] = 0;
            if (m->cut_active && follow && !m->cut_in[k]) {         /* joins a cut under way */
                m->cut_mem[k] = slot_on(m, k); m->cut_in[k] = true;
                if (slot_on(m, k)) slot_toggle(m, k);
            } else if (m->cut_in[k] && !follow) {                    /* leaves it: back at once */
                if (m->cut_mem[k] && !slot_on(m, k)) slot_toggle(m, k);
                m->cut_in[k] = false;
            }
        }
        /* 10 V (high) = the looper is ON, the effects play; 0 V = cut. A port
           left alone sits high (default 1): nothing is ever cut by surprise */
        if (!m->cut_active && c < 0.4f) {
            m->cut_active = true;
            for (int k = 0; k <= N_FX + 1; ++k) {
                if (*m->port[P_FOLLOW0 + k] <= 0.5f) continue;
                m->cut_mem[k] = slot_on(m, k); m->cut_in[k] = true;
                if (slot_on(m, k)) slot_toggle(m, k);
            }
            if (!m->first_run) request_popup(m, D_NAV, "LOOPER", "CUT");
            m->display_dirty = true;
        } else if (m->cut_active && c > 0.6f) {
            m->cut_active = false;
            for (int k = 0; k <= N_FX + 1; ++k) {
                if (!m->cut_in[k]) continue;
                if (m->cut_mem[k] && !slot_on(m, k)) slot_toggle(m, k);
                m->cut_in[k] = false;
            }
            request_popup(m, D_NAV, "LOOPER", "BACK");
            m->display_dirty = true;
        }
    }

    /* ---- the 18 parameters the encoders can reach: the port is an order,
       adopted when it CHANGES; pval[] is the truth ---- */
    for (int f = 0; f < N_FX; ++f)
        for (int e = 0; e < N_ENC; ++e) {
            const ParamSpec *s = &FX_PARAM[f][e];
            if (m->first_run) {
                m->pval[s->port] = *m->port[s->port];
                m->shadow[s->port] = m->last[s->port] = *m->port[s->port];
            } else if (adopt_port(m, s->port, &m->pval[s->port])) {
                menu_to_manual(m, f);                 /* a hand on the web slider */
                m->display_dirty = true;
            }
        }

    /* the amp's six ports: a hand on the web lands in the current amp's slot */
    for (int k = 0; k < AMP_SET_N; ++k) {
        uint32_t p = AMP_SET_PORT[k];
        float av;
        if (m->first_run) {
            /* the pedalboard's saved values are the truth at load: without
               this the amp played my factory table while the web showed his */
            m->shadow[p] = m->last[p] = *m->port[p];
            m->pval[p] = *m->port[p];
            amp_store(m, p, *m->port[p]);
            continue;
        }
        if (adopt_port(m, p, &av)) { m->pval[p] = av; amp_store(m, p, av); m->display_dirty = true; }
    }

    /* the nine chain switches: from the web, adopt; the pedal writes them itself */
    for (int s = 0; s < N_FX + 2; ++s) {
        const int slot = s < N_FX ? s : (s == N_FX ? SLOT_AMP : SLOT_REVERB);
        const uint32_t p = chain_port(slot);
        if (gesture_edge(m, p, LATCH_MS) && !m->first_run) {
            const bool in = !slot_live(m, slot);
            chain_set(m, slot, in, true);
            char body[16];
            snprintf(body, sizeof body, "%.6s %s", slot_name(slot), in ? "IN" : "OUT");
            request_popup(m, D_NAV, "CHAIN", body);
        }
    }
    chain_derive(m);
    if (!slot_visible(m, m->sel) && m->pair_state == PAIR_OFF && !m->back) set_sel(m, slot_step(m, m->sel, +1));

    if (m->first_run) {
        mirror_ports(m);
        /* the amp that was playing when the pedalboard was saved */
        int v = (int)(*m->port[P_AMP_VOICE] + 0.5f);
        if (v >= 0 && v < AMP_N && amp_allowed(v)) m->amp_cur = v;
    } else adopt_extras(m);
    apply_image(m);

    /* ---- the six menus: a change picks an entry and pushes it ---- */
    for (int f = 0; f < N_FX; ++f) {
        uint32_t p = FX_MENU_PORT[f];
        if (m->first_run) {
            m->menu_shown[f] = (int)(*m->port[p] + 0.5f);
            m->shadow[p] = m->last[p] = *m->port[p];
            continue;
        }
        float v;
        if (adopt_port(m, p, &v)) {
            int idx = (int)(clampf(v, 0, 5) + 0.5f);
            m->menu_shown[f] = idx;
            apply_menu(m, f, idx);
        }
    }

    /* ---- virtual encoders, read in DETENTS (the EQ10 reader) ---- */
    int enc_fx = m->pair_state == PAIR_LIVE ? m->pair_last : (m->sel >= N_FX ? FX_DELAY : m->sel);
    if (m->enc_fx != enc_fx) { m->enc_fx = enc_fx; m->display_dirty = true; }
    for (int e = 0; e < 2 * N_ENC; ++e) {
        const int slot = e % N_ENC;
        uint32_t p = (e / N_ENC) ? (uint32_t)(P_ENC4 + slot) : DISP_PORT[D_ENC1 + slot];
        float ev = clampf(*m->port[p], 0.0f, 1.0f);
        if (!m->first_run && ev != m->last[p]) {
            float delta = ev - m->last[p];
            float mag = delta < 0 ? -delta : delta;
            if (mag < RESYNC_JUMP) {                       /* a hand, not a snapshot recall */
                if (mag < m->enc_notch[e] && mag >= NOTCH_FLOOR) m->enc_notch[e] = mag;   /* learn the detent */
                int n = (int)(mag / m->enc_notch[e] + 0.5f);
                if (n < 1) n = 1;
                if (n > MAX_DETENTS) n = MAX_DETENTS;
                encoder_turned(m, e, delta < 0 ? -1 : 1, n, enc_fx);
            }
        }
        m->last[p] = ev;
    }

    /* ---- SELECT (encoder, absolute 1..N, reacts to changes only) ---- */
    v = *m->port[P_SELECT];
    if (m->first_run || v != m->last[P_SELECT]) {
        int want = (int)(v + 0.5f) - 1;
        /* a hidden slot is skipped in the direction the encoder turned, the
           way NAV skips it — before, SELECT landed on it directly */
        if (want >= 0 && want < N_SLOT && !slot_visible(m, want)) {
            const int dir = (v >= m->last[P_SELECT]) ? +1 : -1;
            want = slot_step(m, want, dir);
        }
        set_sel(m, want);
    }
    m->last[P_SELECT] = v;

    /* ---- VALIDATE. Nothing acts at the press: the 2 s door fires while the
       foot is down (pair mode, or the tap tempo on DELAY and TREM, each
       named by a popup), and the short action waits for the release so a
       long press never toggles anything on its way through. Tapping is the
       one exception — a tap must be timed at the press, not at the release. ---- */
    {
        float vv = foot_port(m, P_VALIDATE, P_VALIDATE2);
        bool rising = !m->first_run && vv > 0.5f && m->last[P_VALIDATE] <= 0.5f;
        bool falling = !m->first_run && vv <= 0.5f && m->last[P_VALIDATE] > 0.5f;
        if (rising) { m->val_press_time = m->now; m->val_fired = false; m->on_page2 = false; m->display_dirty = true; }
        if (vv <= 0.5f || m->val_fired) m->pair_hold_val = 0.0f;
        if (m->scn_open) {
            /* On the scenes page switch 2 has its own grammar. Writing a name:
               the press is OK. On a line: let go plays it (or fills it if it
               is empty), kept down it saves over it. */
            if (vv <= 0.5f) {
                if (!m->scn_edit && falling && !m->val_fired) {
                    if (m->scn_row <= N_SCENE - 1) {
                        if (scene_stored(m, m->scn_row)) scene_load(m, m->scn_row);
                        else scene_save(m, m->scn_row);
                    }
                    m->scn_open = false;
                    m->display_dirty = true;
                }
                m->scn_hold = 0.0f;
            } else if (m->val_fired) {
                /* the press already did its work */
            } else if (m->scn_edit) {
                if (rising) { scene_name_keep(m); m->val_fired = true; m->display_dirty = true; }
            } else if (!m->first_run) {
                const float full = AMP_LONG_MS * 0.001f * m->fs;
                const float held = (float)(m->now + nframes - m->val_press_time);
                const float prog = held / full;
                if ((int)(prog * 20.0f) != (int)(m->scn_hold * 20.0f)) m->display_dirty = true;
                m->scn_hold = prog > 1.0f ? 1.0f : prog;
                if (full <= held) {
                    m->val_fired = true;
                    m->scn_hold = 0.0f;
                    if (m->scn_row <= N_SCENE - 1) scene_save(m, m->scn_row);
                    m->scn_open = false;
                    m->display_dirty = true;
                }
            }
        } else {
        if (vv > 0.5f && !m->val_fired && !m->first_run && !m->tuner_on) {
            /* the amp's door is shorter, so the wait bar must be scaled to it
               or it vanishes at 40 % just as the door opens */
            float full = AMP_LONG_MS * 0.001f * m->fs;      /* one door, page 2, the same everywhere */
            float held = (float)(m->now + nframes - m->val_press_time);
            if (held >= ANNOUNCE_FRAC * full) {
                /* VALIDATE's hold is contextual — tempo here, amp there, pair
                   elsewhere — so the word must name the door that is coming,
                   or the gesture is a trap instead of a shortcut */
                /* BUILD55: TUNER opens ALL EFFECTS, DELAY / TREM the tap,
                   every other slot the pair (the amp included) */
                if (m->pair_state != PAIR_OFF) {
                    /* in the pair nothing is written on the text faces: the
                       cell of the drawn screen fills, a twentieth at a time */
                    const float prog = held / full;
                    if ((int)(prog * 20.0f) != (int)(m->pair_hold_val * 20.0f)) m->display_dirty = true;
                    m->pair_hold_val = prog > 1.0f ? 1.0f : prog;
                } else {
                int what = m->tap_mode                ? HOLD_TEMPO
                         : m->sel == SLOT_TUNER       ? (m->back ? HOLD_FRONT : HOLD_BACK)
                         : has_tempo(m->sel)          ? HOLD_TEMPO
                                                      : HOLD_PAIR;
                set_hold(m, what, (held - ANNOUNCE_FRAC * full) / (full * (1.0f - ANNOUNCE_FRAC)));
                }
            }
        }

        if (m->tuner_on) {
            /* the tuner core owns this port: it mutes and unmutes itself */
        } else if (m->tap_mode) {
            if (rising) register_tap(m);
            /* DELAY and TREM: the switch taps until it is held again */
            if (vv > 0.5f && !m->val_fired &&
                m->now + nframes - m->val_press_time >= (uint64_t)(AMP_LONG_MS * 0.001f * m->fs)) {
                m->val_fired = true;
                set_hold(m, HOLD_NONE, 0.0f);
                set_tap_mode(m, false);
                request_popup(m, D_VALIDATE, "TEMPO", "CLOSE");
                m->display_dirty = true;
            }
        } else {
            const float door_ms = AMP_LONG_MS;
            if (vv > 0.5f && !m->val_fired && !m->first_run &&
                m->now + nframes - m->val_press_time >= (uint64_t)(door_ms * 0.001f * m->fs)) {
                m->val_fired = true;
                set_hold(m, HOLD_NONE, 0.0f);
                /* held: on TUNER the list of all effects; elsewhere tempo or
                   pair as in MFX (the amp is chosen on its page 2, line AMP) */
                m->display_dirty = true;
                if (m->pair_state == PAIR_OFF && m->sel == SLOT_TUNER) { m->back = !m->back; m->back_enc = false; }
                else if (m->pair_state == PAIR_CHOOSE) { pair_lock(m); request_popup(m, D_VALIDATE, "PAIR", "LOCKED"); }
                else if (m->pair_state == PAIR_LIVE) { pair_close(m); request_popup(m, D_VALIDATE, "MODE", "NAV"); }
                else if (has_tempo(m->sel)) { m->back = false; set_tap_mode(m, true); m->tap_last_activity = m->now; }
                else {
                    m->back = false; pair_open(m);
                    request_popup(m, D_VALIDATE, "MODE", "PAIR");
                }
            }
            if (falling && !m->val_fired) {                  /* the short action */
                bool refresh_led = true;
                switch (m->pair_state) {
                case PAIR_CHOOSE:                            /* this side: the next effect */
                    m->pair_val = pair_next(m, m->pair_val, m->pair_nav);
                    break;
                case PAIR_LIVE:
                    slot_toggle(m, m->pair_val); m->pair_last = m->pair_val;
                    break;
                default:
                    if (m->sel == SLOT_TUNER) tuner_open(m);
                    else if (m->sel == SLOT_AMP && m->amp_pick) amp_next(m);
                    else if (m->sel == SLOT_AMP) { m->amp_on = !m->amp_on; m->display_dirty = true; }
                    else if (m->sel == SLOT_REVERB) { m->rev_on = !m->rev_on; m->display_dirty = true; }
                    else toggle_fx(m, m->sel);
                    break;
                }
                m->display_dirty = true;
                if (refresh_led) m->disp[D_VALIDATE].led_dirty = true;
            }
        }
        }
        if (vv <= 0.5f) { m->val_fired = false; set_hold(m, HOLD_NONE, 0.0f); }
        m->last[P_VALIDATE] = vv;
        if (vv > 0.5f) m->high_since[P_VALIDATE] = m->now;
    }

    /* ---- TAP footswitch (BUILD54): on any page, any effect. Two presses
       within two seconds set the delay time; the tremolo follows. Counted
       at the press, so it must be assigned momentary. ---- */
    {
        const float tv = *m->port[P_TAP];
        if (!m->first_run && tv > 0.5f && m->last[P_TAP] <= 0.5f) {
            m->tap_held = true; m->tap_hold_fired = false; m->tap_press_t = m->now;
            m->on_page2 = true;
        }
        if (tv <= 0.5f) { if (m->tap_held) m->display_dirty = true; m->tap_held = false; }
        if (m->tap_held && !m->tap_hold_fired &&
            m->now + nframes - m->tap_press_t >= (uint64_t)(AMP_LONG_MS * 0.001f * m->fs)) {
            m->tap_hold_fired = true;                    /* held: the next saved scene */
            m->tap_port_last = 0;                        /* and the press is not half a tap */
            scene_next(m);
        }
        if (!m->first_run && tv > 0.5f && m->last[P_TAP] <= 0.5f) {
            const uint64_t d = m->now - m->tap_port_last;
            if (m->tap_port_last && d < (uint64_t)(2.0f * m->fs) && d > (uint64_t)(0.02f * m->fs)) {
                m->dl_time_target_ms = clampf((float)d * 1000.0f / m->fs, 20.0f, 2000.0f);
                m->trem_sync = true;
                push_port(m, P_DL_TIME, m->dl_time_target_ms);
                tempo_popup(m, D_NAV);
            }
            m->tap_port_last = m->now;
            m->display_dirty = true;
        }
        m->last[P_TAP] = tv;
    }
    {   /* the Scene footswitch: released short, the next saved scene; kept
           down a second, what plays now is saved */
        const float sv = *m->port[P_SCENE_NEXT];
        const bool down = sv > 0.5f, was_down = m->last[P_SCENE_NEXT] > 0.5f;
        if (!m->first_run && down && !was_down) {
            m->scn_next_held = true; m->scn_next_fired = false; m->scn_next_press_t = m->now;
            m->on_page2 = true;
            m->display_dirty = true;
        }
        if (m->scn_next_held && !m->scn_next_fired &&
            m->now + nframes - m->scn_next_press_t >= (uint64_t)(SCENE_SAVE_MS * 0.001f * m->fs)) {
            m->scn_next_fired = true;
            scene_save(m, scene_to_fill(m));
        }
        if (!down && m->scn_next_held) {
            m->scn_next_held = false;
            if (!m->scn_next_fired) scene_next(m);
        }
        m->last[P_SCENE_NEXT] = sv;
    }

    /* ---- scenes: the storage ports follow the host (pedalboard load, web);
       the recall port acts on a change ---- */
    for (int k = 0; k < N_SCENE; ++k) {
        const uint32_t sp[3] = { (uint32_t)(P_SCENE_MASK0 + k), (uint32_t)(P_SCENE_AMP0 + k), (uint32_t)(P_SCENE_TEMPO0 + k) };
        for (int q = 0; q < 3; ++q) {
            if (m->first_run) { m->pval[sp[q]] = m->shadow[sp[q]] = m->last[sp[q]] = *m->port[sp[q]]; continue; }
            float sv;
            if (adopt_port(m, sp[q], &sv)) m->pval[sp[q]] = sv;
        }
    }
    {
        const float sc = *m->port[P_SCENE];
        if (!m->first_run && sc != m->last[P_SCENE]) {
            const int k = (int)(sc + 0.5f) - 1;
            if (k >= 0 && k < N_SCENE) scene_load(m, k);
        }
        m->last[P_SCENE] = sc;
    }

    /* ---- PAGE 2 button (BUILD55): ANY change turns the pedal round, like
       the pair contact (an encoder's button flips a toggled port) ---- */
    {
        const float gv = *m->port[P_PAGE2];
        const bool echo = m->pending[P_PAGE2] && gv == m->shadow[P_PAGE2];   /* our own write landing */
        if (echo) m->pending[P_PAGE2] = 0;
        if (!m->first_run && gv != m->last[P_PAGE2] && !m->tuner_on && !echo) {
            if (m->pair_state != PAIR_OFF) pair_close(m);
            if (m->tap_mode) set_tap_mode(m, false);
            { m->back = !m->back; m->back_enc = false; }
            m->display_dirty = true;
        }
        m->last[P_PAGE2] = gv;
        /* the port says which side is up, so the web and the button agree
           even when the pedal turned round by itself (switch 1, the tuner) */
        const float want = m->back ? 1.0f : 0.0f;
        if (!m->first_run && want != gv && !m->pending[P_PAGE2]) { m->shadow[P_PAGE2] = -1.0f; push_port(m, P_PAGE2, want); }
    }

    /* ---- PAIR MODE contact: ANY change opens or closes it. Clicks and
       turns are the same event on an encoder (measured on EQ10), so this
       port must react to the change itself, never to a press pattern. ---- */
    {
        float pv = *m->port[P_PAIR_MODE];
        if (m->first_run) m->last[P_PAIR_MODE] = pv;
        else if (pv != m->last[P_PAIR_MODE]) {
            m->last[P_PAIR_MODE] = pv;
        }
    }

    /* ---- per-effect ON ports: at first run the level is the saved state
       (web toggle); afterwards the same edge rule as everything else ---- */
    for (int i = 0; i < N_FX; ++i) {
        uint32_t p = FX_ON_PORT[i];
        if (m->first_run) { set_fx(m, i, *m->port[p] > 0.5f); m->last[p] = *m->port[p]; continue; }
        /* the press toggles, as always. Keeping the foot down past LONG_MS
           ALSO points this effect, so the three encoders land on it without a
           step of navigation — pointing destroys nothing, so it costs the
           toggle nothing and a latched web source is unaffected. */
        float fv = *m->port[p];
        /* BUILD71: a port no footswitch of the Dwarf holds is driven by MIDI or the
           web page, which send a state, not a press: its level is the state */
        if (!m->disp[D_DRIVE + i].addr) {
            if (fv != m->last[p]) {
                m->last[p] = fv;
                if (m->fx_live[i] && m->fx_on[i] != (fv > 0.5f)) toggle_fx(m, i);
            }
            continue;
        }
        if (fv > 0.5f && m->last[p] <= 0.5f) { m->fx_press_time[i] = m->now; m->fx_fired[i] = false; }
        if (fv > 0.5f && !m->fx_fired[i] &&
            m->now + nframes - m->fx_press_time[i] >= (uint64_t)(LONG_MS * 0.001f * m->fs)) {
            m->fx_fired[i] = true;
            if (m->pair_state == PAIR_LIVE) {
                if (i == m->pair_nav || i == m->pair_val) m->pair_last = i;
                m->display_dirty = true;
            } else if (slot_visible(m, i)) {          /* never bring a hidden effect back to the cursor */
                if (m->tuner_on) tuner_close(m);
                set_sel(m, i);
            }
        }
        if (fv <= 0.5f) m->fx_fired[i] = false;
        if (gesture_edge(m, p, LATCH_MS) && m->fx_live[i]) {   /* a removed effect does not answer */
            toggle_fx(m, i);
            if (m->pair_state == PAIR_LIVE && (i == m->pair_nav || i == m->pair_val)) m->pair_last = i;
            m->disp[D_DRIVE + i].led_dirty = true;
        }
    }
    m->first_run = false;
}

/* ---------------------------------------------------------------- state */

static LV2_State_Status mfx_save(LV2_Handle inst, LV2_State_Store_Function store,
                                 LV2_State_Handle h, uint32_t flags,
                                 const LV2_Feature *const *features)
{
    (void)flags; (void)features;
    Mfx *m = (Mfx *)inst;
    if (!m->urid_state) return LV2_STATE_ERR_NO_FEATURE;
    MfxImage img;
    memset(&img, 0, sizeof img);
    img.version = MFX_STATE_VERSION; img.n_ports = N_PORTS; img.n_fx = N_FX;
    img.n_amp = AMP_N; img.n_set = AMP_SET_N;
    img.amp_cur = m->amp_cur; img.amp_on = m->amp_on; img.rev_on = m->rev_on;
    img.amp_shown = m->amp_shown; img.rev_shown = m->rev_shown;
    img.amp_live = m->amp_live; img.rev_live = m->rev_live;
    for (int i = 0; i < N_FX; ++i) {
        img.fx_on[i] = m->fx_on[i]; img.fx_live[i] = m->fx_live[i]; img.fx_shown[i] = m->fx_shown[i];
    }
    memcpy(img.amp_set, m->amp_set, sizeof img.amp_set);
    memcpy(img.pval, m->pval, sizeof img.pval);
    if (m->urid_names)
        store(h, m->urid_names, m->scene_name, sizeof m->scene_name, m->urid_chunk,
              LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
    return store(h, m->urid_state, &img, sizeof img, m->urid_chunk,
                 LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
}

static LV2_State_Status mfx_restore(LV2_Handle inst, LV2_State_Retrieve_Function retrieve,
                                    LV2_State_Handle h, uint32_t flags,
                                    const LV2_Feature *const *features)
{
    (void)flags; (void)features;
    Mfx *m = (Mfx *)inst;
    if (!m->urid_state) return LV2_STATE_ERR_NO_FEATURE;
    if (m->urid_names) {             /* the scene names: all four or nothing */
        size_t nsize = 0; uint32_t ntype = 0, nfl = 0;
        const void *names = retrieve(h, m->urid_names, &nsize, &ntype, &nfl);
        if (names && nsize == sizeof m->names_in) {
            memcpy(m->names_in, names, sizeof m->names_in);
            for (int k = 0; k < N_SCENE; ++k) m->names_in[k][SCENE_NAME_N] = 0;
            m->names_ready = 1;
        }
    }
    size_t size = 0; uint32_t type = 0, fl = 0;
    const void *data = retrieve(h, m->urid_state, &size, &type, &fl);
    if (!data || size < 5 * sizeof(uint32_t)) return LV2_STATE_ERR_NO_PROPERTY;
    /* Read the image by ITS OWN counts, and take what fits: ports, amps and
       settings added since it was saved simply keep their defaults. Before
       this, every build that added a port threw all the amp settings away. */
    const uint32_t *hd = (const uint32_t *)data;
    const uint32_t ver = hd[0], np = hd[1], nfx = hd[2], namp = hd[3], nset = hd[4];
    if (ver < 3u || nfx != N_FX || np > 4096u || namp > 256u || nset > 64u) return LV2_STATE_ERR_BAD_TYPE;
    const size_t head = 5 * sizeof(uint32_t) + 7 * sizeof(int32_t) + 3 * N_FX * sizeof(int32_t);
    const size_t need = head + (size_t)namp * nset * sizeof(float) + (size_t)np * sizeof(float);
    if (size < need) return LV2_STATE_ERR_BAD_TYPE;
    MfxImage *img = &m->img_in;
    memset(img, 0, sizeof *img);
    memcpy(img, data, head);                                   /* the fixed part, same layout */
    img->n_ports = N_PORTS; img->n_amp = AMP_N; img->n_set = AMP_SET_N;
    const float *as = (const float *)((const char *)data + head);
    for (uint32_t a = 0; a < AMP_N; ++a)
        for (uint32_t k = 0; k < AMP_SET_N; ++k)
            img->amp_set[a][k] = (a < namp && k < nset) ? as[a * nset + k] : AMP_SET_DEFAULT[a][k];
    if (ver < 4u)                    /* the amp gate was 0..1 before BUILD47 */
        for (uint32_t a = 0; a < AMP_N && a < namp; ++a) {
            const float g = img->amp_set[a][6];
            img->amp_set[a][6] = g <= 0.001f ? -80.0f : -70.0f + 40.0f * clampf(g, 0.0f, 1.0f);
        }
    const float *pv = as + (size_t)namp * nset;
    for (uint32_t p = 0; p < N_PORTS; ++p) img->pval[p] = p < np ? pv[p] : m->pval[p];
    img->version = MFX_STATE_VERSION;
    m->img_ready = 1;                /* run() applies it, on the audio thread */
    return LV2_STATE_SUCCESS;
}

static const LV2_State_Interface STATE_IFACE = { mfx_save, mfx_restore };

/* Called from read_controls, after the first-run mirroring, so the saved
   image wins over whatever the ports say. The ports' current values are
   marked as already seen, so the old values they may still hold are not
   taken for a fresh hand on the web. */
static void apply_image(Mfx *m)
{
    if (m->names_ready) {
        memcpy(m->scene_name, m->names_in, sizeof m->scene_name);
        m->names_ready = 0;
        m->display_dirty = true;
    }
    if (!m->img_ready) return;
    const MfxImage *img = &m->img_in;
    m->amp_cur = img->amp_cur >= 0 && img->amp_cur < AMP_N ? img->amp_cur : 0;
    m->amp_on = img->amp_on != 0; m->rev_on = img->rev_on != 0;
    m->amp_shown = img->amp_shown != 0; m->rev_shown = img->rev_shown != 0;
    m->amp_live = img->amp_live != 0; m->rev_live = img->rev_live != 0;
    for (int i = 0; i < N_FX; ++i) {
        set_fx(m, i, img->fx_on[i] != 0);
        m->fx_live[i] = img->fx_live[i] != 0; m->fx_shown[i] = img->fx_shown[i] != 0;
    }
    memcpy(m->amp_set, img->amp_set, sizeof m->amp_set);
    for (int p = 2; p < N_PORTS; ++p) {
        if (p == P_NAV || p == P_VALIDATE || p == P_SELECT || p == P_PAIR_MODE || p == P_TAP || p == P_PAGE2 || p == P_SCENE) continue;
        if (p >= P_ENC1 && p <= P_ENC3) continue;
        if (p >= P_ENC4 && p <= P_ENC6) continue;
        m->pval[p] = img->pval[p];
        m->shadow[p] = m->last[p] = *m->port[p];
        (void)0;
    }
#ifdef MFX_ACOUSTIC
    m->fx_live[FX_FUZZ] = m->fx_shown[FX_FUZZ] = false;
#endif
    if (!amp_allowed(m->amp_cur)) m->amp_cur = AMP_ORDER[0];
    m->img_ready = 0;
    m->display_dirty = true;
}

/* ---------------------------------------------------------------- LV2 API */

static LV2_Handle instantiate(const LV2_Descriptor *desc, double rate,
                              const char *bundle, const LV2_Feature *const *features)
{
    (void)desc; (void)bundle;
    tanh_build();
    Mfx *m = (Mfx *)calloc(1, sizeof(Mfx));
    if (!m) return NULL;
    m->scr2.second = 1;
    for (int i = 0; features && features[i]; ++i)
        if (!strcmp(features[i]->URI, LV2_URID__map)) {
            LV2_URID_Map *map = (LV2_URID_Map *)features[i]->data;
            m->urid_state = map->map(map->handle, MFX_URI "#state");
            m->urid_chunk = map->map(map->handle, LV2_ATOM__Chunk);
            m->urid_names = map->map(map->handle, MFX_URI "#scene_names");
            mc6_init(&m->mc6, map);
            wm_init(&m->web);
        } else if (!strcmp(features[i]->URI, ALABS_HMI__WidgetDraw) && features[i]->data) {
            const ALABS_HMI_WidgetDraw *wd = (const ALABS_HMI_WidgetDraw *)features[i]->data;
            if (wd->size >= ALABS_HMI_WIDGETDRAW_SIZE_BASE && wd->draw_bitmap) { m->scr.draw = wd; m->scr2.draw = wd; }
        }
    m->fs = (float)rate;
    for (int i = 0; i < N_PORTS; ++i) m->port[i] = &m->dummy[i];

    m->dummy[P_SELECT] = 1.0f; m->dummy[P_XFADE] = 500.0f; m->dummy[P_HOLD] = 2000.0f;
    m->dummy[P_DRIVE] = 0.5f; m->dummy[P_DRIVE_TONE] = 5000.0f; m->dummy[P_DRIVE_LEVEL] = 0.0f;
    m->dummy[P_FUZZ] = 0.6f; m->dummy[P_FUZZ_TONE] = 4500.0f; m->dummy[P_FUZZ_LEVEL] = 0.0f;
    m->dummy[P_CH_RATE] = 0.4f; m->dummy[P_CH_DEPTH] = 0.5f; m->dummy[P_CH_MIX] = 0.5f;
    m->dummy[P_DL_TIME] = 400.0f; m->dummy[P_DL_FB] = 0.4f; m->dummy[P_DL_MIX] = 0.4f;
    m->dummy[P_DL_TAIL] = 0.0f; m->dummy[P_GATE] = -80.0f;
    m->dummy[P_SOLO_BODY] = 5.0f; m->dummy[P_SOLO_SUSTAIN] = 0.5f; m->dummy[P_SOLO_LEVEL] = 4.0f;
    m->dummy[P_TREM_DEPTH] = 0.6f; m->dummy[P_TREM_SHAPE] = 0.3f; m->dummy[P_TREM_DIV] = 2.0f;
    m->dummy[P_ENC1] = m->dummy[P_ENC2] = m->dummy[P_ENC3] = 0.5f;
    m->dummy[P_DL_DIV] = 0.0f; m->dummy[P_DL_TONE] = 3500.0f; m->dummy[P_DL_WOW] = 0.15f;
    m->dummy[P_TUNER_REF] = 440.0f;
    m->dummy[P_RV_DECAY] = 0.5f; m->dummy[P_RV_DAMPING] = 0.4f; m->dummy[P_RV_MIX] = 0.3f;
    m->dummy[P_RV_RATIO] = 2.0f; m->dummy[P_RV_TONE] = 0.6f; m->dummy[P_RV_SHIMMER] = 0.0f;
    m->dummy[P_RV_MENU] = 0.0f; m->dummy[P_RV_LEVEL] = 0.0f;
    m->dummy[P_SCREEN_NAV] = 0.0f;
    m->dummy[P_LOOP_CUT] = 1.0f;
    m->dummy[P_OCT_VOICE] = 0.0f; m->dummy[P_OCT_PAD] = 0.0f; m->dummy[P_OCT_VOLUME] = 0.0f; m->dummy[P_TAP] = 0.0f; m->dummy[P_PAGE2] = 0.0f;
    for (int k = P_CH_LEVEL; k < N_PORTS; ++k) m->dummy[k] = 0.0f;
    m->lv_ch = m->lv_tr = m->lv_dl = 1.0f;
    for (int k = 0; k <= N_FX + 1; ++k) m->dummy[P_FOLLOW0 + k] = (P_FOLLOW0 + k == P_FOLLOW0 + SLOT_AMP) ? 0.0f : 1.0f;
    m->dummy[P_DRIVE_GATE_DB] = m->dummy[P_FUZZ_GATE_DB] = m->dummy[P_AMP_GATE_DB] = -80.0f;
    for (int k = P_CHON_DRIVE; k <= P_CHON_REV; ++k) m->dummy[k] = 0.0f;   /* push buttons at rest */
    m->rev_dry = 1.0f;
    m->dummy[P_OCT_MIX] = 0.5f; m->dummy[P_OCT_TONE] = 2200.0f; m->dummy[P_OCT_SPLIT] = 12000.0f;
    m->dummy[P_AMP_GAIN] = 0.35f; m->dummy[P_AMP_MID] = 0.5f; m->dummy[P_AMP_LEVEL] = 0.0f;
    m->dummy[P_AMP_BASS] = 0.5f; m->dummy[P_AMP_TREBLE] = 0.5f; m->dummy[P_AMP_PRESENCE] = 0.4f;
    m->dummy[P_AMP_MASTER] = 0.75f; m->dummy[P_AMP_BRIGHT] = 0.55f;
    m->dummy[P_ENC4] = m->dummy[P_ENC5] = m->dummy[P_ENC6] = 0.5f;
    m->dummy[P_WEB_ENC1] = m->dummy[P_WEB_ENC2] = m->dummy[P_WEB_ENC3] = 0.5f;
    m->dummy[P_TUNER_NAV] = 1.0f;
    m->dummy[P_MC_CH] = 16.0f;
    m->enc_fx = -1;
    for (int e = 0; e < 2 * N_ENC; ++e) m->enc_notch[e] = NOTCH_GUESS;

    for (int i = 0; features && features[i]; ++i) {
        if (!strcmp(features[i]->URI, LV2_HMI__WidgetControl))
            m->hmi = (const LV2_HMI_WidgetControl *)features[i]->data;
        if (!strcmp(features[i]->URI, LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI))
            m->portreq = (const LV2_ControlInputPort_Change_Request *)features[i]->data;
    }

    m->first_run = true;
    m->sel = 0;
    for (int i = 0; i < N_FX; ++i) { m->fx_shown[i] = true; m->fx_live[i] = true; }
    m->amp_live = m->amp_shown = m->rev_live = m->rev_shown = true;
#ifdef MFX_ACOUSTIC
    m->fx_live[FX_FUZZ] = m->fx_shown[FX_FUZZ] = false;   /* no fuzz on an acoustic */
    m->amp_cur = AMP_PIEZO;
    m->amp_on = true;                                     /* the preamp is the first thing */
#endif

    m->gate_att = 1.0f - f_exp(-1.0f / (0.0005f * m->fs));
    m->gate_rel = 1.0f - f_exp(-1.0f / (0.120f * m->fs));
    m->gate_open = true;
    sm_init(&m->gate_gain, m->fs, 1.0f);

    sat_init(&m->fuzz, m->fs, 2);
    sat_init(&m->drive, m->fs, 0);

    m->cmp_red = 1.0f; m->cmp_cnt = 1;
    m->cmp_att = 1.0f - f_exp(-1.0f / (0.005f * m->fs));
    m->cmp_rel = 1.0f - f_exp(-1.0f / (0.150f * m->fs));
    m->body_cached = -1000.0f;
    sm_init(&m->solo_level, m->fs, 1.0f);
    sm_init(&m->solo_makeup, m->fs, 1.0f);
    sm_init(&m->trem_depth, m->fs, 0.6f);
    sm_init(&m->trem_shape, m->fs, 0.3f);

    m->ch_len = (uint32_t)(CHORUS_MAX_MS * 0.001f * m->fs) + 8;
    m->ch_buf = (float *)calloc(m->ch_len, sizeof(float));
    hp1_set(&m->ch_hp, 150.0f, m->fs);
    lp1_set(&m->ch_lp, 6500.0f, m->fs);
    sm_init(&m->ch_mix, m->fs, 0.5f);

    if (mfx_amp_create) m->amp = mfx_amp_create(rate);
    amp_init(&m->ampb, m->fs);
    if (!rv_alloc(&m->revb, m->fs)) { free(m); return NULL; }
    for (int v = 0; v < AMP_N; ++v)
        for (int k = 0; k < AMP_SET_N; ++k) m->amp_set[v][k] = AMP_SET_DEFAULT[v][k];

    m->oct_buf = (float *)calloc(OE_BUF, sizeof(float));
    if (m->oct_buf) oe_init(&m->oct, m->fs, m->oct_buf);
    sp_init(&m->splice, m->fs);
    sp_set_semitones(&m->splice, -12.0f);
    m->oct.sp = &m->splice;
    m->oct_tone_cached = m->oct_split_cached = -1.0f;

    m->dl_len = (uint32_t)(MAX_DELAY_SEC * m->fs) + 8;
    m->dl_buf = (float *)calloc(m->dl_len, sizeof(float));
    m->dl_time_smp = 0.4f * m->fs;
    lp1_set(&m->dl_tone, 3500.0f, m->fs);
    m->dl_tone_cached = 3500.0f;
    sm_init(&m->dl_fb, m->fs, 0.4f);
    if (!m->ch_buf || !m->dl_buf || !m->oct_buf) {
        sp_free(&m->splice); free(m->ch_buf); free(m->dl_buf); free(m->oct_buf); free(m);
        return NULL;
    }

    /* the tuner engine, taken whole from dwarf-tuner v18 */
    m->tuner = tuner_new(rate);
    if (m->tuner) {
        static const TunerUI sink = { NULL, tun_set_label, tun_set_value, NULL, NULL, tun_set_led, NULL };
        TunerUI ui = sink; ui.ctx = m;
        m->tun_ui = ui;
        tuner_set_ui(m->tuner, &m->tun_ui);
    }
    snprintf(m->tun_needle, sizeof m->tun_needle, "---|---");
    snprintf(m->tun_value, sizeof m->tun_value, "--");
    m->tun_led = TUNER_COLOUR;

    m->tick_smp = (uint32_t)(0.040f * m->fs);
    if (m->tick_smp < 64) m->tick_smp = 64;
    m->budget = SCREEN_BURST;
    for (int i = 0; i < N_DISP; ++i) { forget_cache(&m->disp[i]); m->disp[i].c_led_colour = -1; }
    m->disp[D_SELECT].has_bar = true;
    /* all six, not three: without this the page-2 indicators were never sent
       and their bars sat at zero whatever the value said */
    for (int e = 0; e < 2 * N_ENC; ++e) { m->disp[D_ENC1 + e].has_bar = true; m->disp[D_ENC1 + e].no_led = true; }
    m->disp[D_SELECT].no_led = true;
    render_displays(m);
    m->display_dirty = true;
    return (LV2_Handle)m;
}

static void connect_port(LV2_Handle inst, uint32_t port, void *data)
{
    Mfx *m = (Mfx *)inst;
    if (port >= N_PORTS) return;
    if (port == P_MC_MIDI) { m->mc6.out = (LV2_Atom_Sequence *)data; return; }   /* the only port that is not a float */
    m->port[port] = data ? (float *)data : &m->dummy[port];
}

static void activate(LV2_Handle inst)
{
    Mfx *m = (Mfx *)inst;
    if (m->tuner) tuner_activate(m->tuner);
    rv_clear(&m->revb);
    if (m->oct_buf) { oe_reset(&m->oct); m->oct_tone_cached = m->oct_split_cached = -1.0f; }
    memset(m->ch_buf, 0, m->ch_len * sizeof(float));
    memset(m->dl_buf, 0, m->dl_len * sizeof(float));
    bq_reset(&m->fuzz.up1); bq_reset(&m->fuzz.up2); bq_reset(&m->fuzz.down1); bq_reset(&m->fuzz.down2);
    bq_reset(&m->drive.up1); bq_reset(&m->drive.up2); bq_reset(&m->drive.down1); bq_reset(&m->drive.down2);
    m->env = 0.0f; m->cmp_env = 0.0f;
}

/* Hermite read from a ring buffer, `pos` samples behind write index w */
static inline float ring_read(const float *buf, uint32_t len, uint32_t w, float pos)
{
    float rp = (float)w - pos;
    if (rp < 0.0f) rp += (float)len;
    /* a tiny negative rp rounds up to EXACTLY len once len is added: wrap the
       float itself, not just the index, or the fraction becomes len (found by
       the random session as a 6e6 bang in the chorus) */
    if (rp >= (float)len) rp -= (float)len;
    if (rp < 0.0f) rp = 0.0f;
    uint32_t i0 = (uint32_t)rp;
    if (i0 >= len) i0 = len - 1;
    float t = rp - (float)i0;
    uint32_t im1 = (i0 == 0) ? len - 1 : i0 - 1;
    uint32_t i1 = i0 + 1; if (i1 >= len) i1 = 0;
    uint32_t i2 = i1 + 1; if (i2 >= len) i2 = 0;
    return hermite(buf[im1], buf[i0], buf[i1], buf[i2], t);
}

#ifdef MFX_DEBUG_STAGES
float dbg_stage[8];
#define STAGE(k, v) do { float a_ = (v) < 0 ? -(v) : (v); if (a_ > dbg_stage[k]) dbg_stage[k] = a_; } while (0)
#else
#define STAGE(k, v) do {} while (0)
#endif

/* Microseconds actually spent in run(), so the cost can be read on the
   machine instead of guessed from a desktop. CLOCK_MONOTONIC only, no
   allocation, no syscall on any sane libc (it is a vDSO read); if the clock
   is unavailable the port simply stays at zero. */
static inline double now_us(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return 0.0;
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec * 1e-3;
}

/* BUILD71: an effect turned on from the feet or by a scene moves its ON port too, so
   the web button, the MIDI assignment and the saved pedalboard hold the true state.
   Only where the port's level IS the state: a port held by a Dwarf footswitch carries
   presses, and a value written there would be read as one. */
static void sync_on_ports(Mfx *m)
{
    if (m->now == 0) return;         /* the very first block: the host is still handing over its own values */
    for (int i = 0; i < N_FX; ++i) {
        const uint32_t p = FX_ON_PORT[i];
        if (m->disp[D_DRIVE + i].addr) continue;
        m->shadow[p] = *m->port[p];
        push_port(m, p, m->fx_on[i] ? 1.0f : 0.0f);
    }
    m->shadow[P_AMP_ON] = *m->port[P_AMP_ON];
    push_port(m, P_AMP_ON, m->amp_on ? 1.0f : 0.0f);
}

/* BUILD71: the controller's switches, in the order of their ports */
static void mc_feedback(Mfx *m)
{
    int letter[N_FX + 2];
    bool on[N_FX + 2];
    for (int k = 0; k < N_FX; ++k) on[k] = m->fx_on[k];
    on[N_FX] = m->amp_on;
    on[N_FX + 1] = m->rev_on;
    for (int k = 0; k < N_FX + 2; ++k) letter[k] = (int)(*m->port[P_MC_DRIVE + k] + 0.5f);
    mc6_feedback(&m->mc6, (double)m->now / m->fs, (int)(*m->port[P_MC_CH] + 0.5f), letter, on, N_FX + 2,
                 *m->port[P_MC_TEST]);
}

static void run(LV2_Handle inst, uint32_t nframes)
{
    const double t_enter = now_us();
    Mfx *m = (Mfx *)inst;
    m->block = nframes;
    mc6_begin_block(&m->mc6);
    *m->port[P_MC_DIAG] = (float)m->mc6.sent;
    const float *in = m->port[P_IN];
    float *out = m->port[P_OUT];
    if (out == &m->dummy[P_OUT] || in == &m->dummy[P_IN]) {
        m->now += nframes;
        *m->port[P_CPU_OUT] = (float)m->cpu_us;
        return;
    }

    read_controls(m, nframes);

    float fs = m->fs;

    /* ---- the tuner owns the audio while it runs: its own core mutes and
       restores on VALIDATE, and no effect is processed meanwhile ---- */
    if (m->tuner_on && m->tuner) {
        TunerCtl tc;
        memset(&tc, 0, sizeof tc);
        tc.step = foot_port(m, P_VALIDATE, P_VALIDATE2);
        if (m->tun_prime) { tc.step = (m->tun_prime == 2) ? 1.0f : 0.0f; m->tun_prime--; }
        tc.mute_on = 1.0f;
        tc.ref_a = clampf(*m->port[P_TUNER_REF], 415.0f, 466.0f);
        tc.long_ms = 4000.0f;          /* no medium or long gesture here: only the mute */
        tc.look = 1.0f;                /* the needle */
        tuner_run(m->tuner, in, NULL, out, nframes, &tc, &m->tun_cents, &m->tun_freq);
        bool heard = tuner_note_midi(m->tuner) > 0;
        if (heard != m->tun_heard) { m->tun_heard = heard; m->display_dirty = true; }
        goto screen;
    }
    const float *pv = m->pval;
    {   /* 0 = off, otherwise -70 to -30 dB, like the amp's. Without this the
           two gates were declared and displayed but never actually read. */
        const float gf = m->pval[P_FUZZ_GATE_DB], gd = m->pval[P_DRIVE_GATE_DB];   /* dB */
        m->fuzz.g_thr  = gf <= -79.5f ? 0.0f : db2gain(clampf(gf, -80.0f, -20.0f));
        m->drive.g_thr = gd <= -79.5f ? 0.0f : db2gain(clampf(gd, -80.0f, -20.0f));
    }
    sat_update(&m->fuzz, fs, pv[P_FUZZ], clampf(pv[P_FUZZ_TONE], 1500.0f, 8000.0f),
               clampf(pv[P_FUZZ_LEVEL], -24.0f, 12.0f), 2);
    int dtype = (*m->port[P_DRIVE_TYPE] > 0.5f) ? 1 : 0;
    sat_update(&m->drive, fs, pv[P_DRIVE], clampf(pv[P_DRIVE_TONE], 1500.0f, 8000.0f),
               clampf(pv[P_DRIVE_LEVEL], -24.0f, 12.0f), dtype);

    float xfade_ms = clampf(*m->port[P_XFADE], 0.0f, 5000.0f);
    float xstep = xfade_ms > 0.5f ? 1.0f / (xfade_ms * 0.001f * fs) : 0.0f;
    /* a dead effect is not merely off: its block is skipped entirely, which
       is the only way switching one off buys any processor back */
    const bool live_oct = m->fx_live[FX_OCTAVE], live_fuzz = m->fx_live[FX_FUZZ];
    const bool live_drive = m->fx_live[FX_DRIVE], live_solo = m->fx_live[FX_SOLO];
    const bool live_chorus = m->fx_live[FX_CHORUS], live_trem = m->fx_live[FX_TREM];
    const bool live_delay = m->fx_live[FX_DELAY];
    m->xf_fuzz.target   = m->fx_on[FX_FUZZ]   && live_fuzz;
    m->xf_drive.target  = m->fx_on[FX_DRIVE]  && live_drive;
    m->xf_solo.target   = m->fx_on[FX_SOLO]   && live_solo;
    m->xf_chorus.target = m->fx_on[FX_CHORUS] && live_chorus;
    m->xf_trem.target   = m->fx_on[FX_TREM] && live_trem;
    m->xf_oct.target    = m->fx_on[FX_OCTAVE] && live_oct;
    m->xf_amp.target    = m->amp_on && m->amp_live;
    m->xf_rev.target    = m->rev_on && m->rev_live;
    const float rev_gain = db2gain(clampf(m->pval[P_RV_LEVEL], -24.0f, 12.0f));
    rv_set(&m->revb, m->pval[P_RV_DECAY], m->pval[P_RV_DAMPING], m->pval[P_RV_MIX],
           m->pval[P_RV_RATIO], m->pval[P_RV_TONE], m->pval[P_RV_SHIMMER]);
    {   /* the amp reads its own slot, which is the truth; the ports mirror it */
        int cab = (int)(m->pval[P_AMP_CAB] + 0.5f);
        if (cab < 0 || cab >= CAB_N) cab = AMP_VOICE[m->amp_cur].cab;
        amp_update(&m->ampb, m->amp_cur, cab,
                   m->amp_set[m->amp_cur][0],                       /* gain   */
                   m->amp_set[m->amp_cur][3],                       /* bass   */
                   m->amp_set[m->amp_cur][2],                       /* mid    */
                   m->amp_set[m->amp_cur][4],                       /* treble */
                   clampf(m->pval[P_AMP_PRESENCE], 0.0f, 1.0f),
                   m->amp_set[m->amp_cur][5],                       /* level  */
                   m->amp_set[m->amp_cur][1],                       /* master */
                   clampf(m->pval[P_AMP_BRIGHT], 0.0f, 1.0f),
                   m->amp_set[m->amp_cur][6]);                      /* gate   */
    }

    /* octave: his knobs, his control-rate part once per block */
    m->oct.k_mix    = pv[P_OCT_MIX];
    m->oct.k_tone   = pv[P_OCT_TONE];
    m->oct.k_split  = pv[P_OCT_SPLIT];
    m->oct.voice    = (int)(pv[P_OCT_VOICE] + 0.5f);
    m->oct.k_pad    = pv[P_OCT_PAD];
    m->oct.k_vol_db = pv[P_OCT_VOLUME];
    oe_control(&m->oct);

    /* tremolo: period = tempo / div */
    m->trem_depth.tgt = clampf(pv[P_TREM_DEPTH], 0.0f, 1.0f);
    m->trem_shape.tgt = clampf(pv[P_TREM_SHAPE], 0.0f, 1.0f);
    float trem_div = pv[P_TREM_DIV] >= 3.0f ? 4.0f : (pv[P_TREM_DIV] >= 1.5f ? 2.0f : 1.0f);
    float trem_inc = trem_div / (m->dl_time_target_ms * 0.001f * fs);   /* pulses per BEAT */
    if (trem_inc > 0.5f) trem_inc = 0.5f;
    if (m->trem_sync) { m->trem_phase = 0.0f; m->trem_sync = false; }

    /* gate with hysteresis: opens at thr, closes 6 dB below */
    float gate_db = *m->port[P_GATE];
    bool gate_on = gate_db > -89.0f;
    float gate_thr = db2gain(clampf(gate_db, -90.0f, -20.0f));
    float gate_close = gate_thr * 0.5f;

    /* solo */
    float body_db = clampf(pv[P_SOLO_BODY], 0.0f, 12.0f);
    if (body_db != m->body_cached) { m->body_cached = body_db; bq_peak(&m->body, 900.0f, fs, 0.8f, body_db); }
    float sustain = clampf(pv[P_SOLO_SUSTAIN], 0.0f, 1.0f);
    m->solo_ratio  = 1.0f + 3.0f * sustain;                 /* 1:1 .. 4:1 */
    m->solo_thr_db = -36.0f;
    m->solo_slope  = 1.0f - 1.0f / m->solo_ratio;
    m->solo_makeup.tgt = db2gain((-21.5f - m->solo_thr_db) * m->solo_slope);  /* unity for a -20 dBFS peak note (measured) */
    m->solo_level.tgt  = db2gain(clampf(pv[P_SOLO_LEVEL], 0.0f, 12.0f));

    /* chorus */
    float ch_rate = clampf(pv[P_CH_RATE], 0.05f, 8.0f);
    float ch_inc = ch_rate / fs;
    float ch_base_a = 0.012f * fs, ch_base_b = 0.022f * fs;                    /* 12 and 22 ms */
    float ch_mod = clampf(pv[P_CH_DEPTH], 0.0f, 1.0f) * 0.006f * fs;     /* up to 6 ms */
    m->ch_mix.tgt = clampf(pv[P_CH_MIX], 0.0f, 1.0f);

    /* delay */
    int dl_div_i = (int)(clampf(pv[P_DL_DIV], 0, N_DL_DIV - 1) + 0.5f);
    float dl_target = m->dl_time_target_ms * DL_DIV_MUL[dl_div_i] * 0.001f * fs;   /* beat x subdivision */
    if (dl_target < 8.0f) dl_target = 8.0f;
    {   /* tone of the repeats, only recomputed when it moves */
        float t = clampf(*m->port[P_DL_TONE], 800.0f, 12000.0f);
        if (t != m->dl_tone_cached) { m->dl_tone_cached = t; lp1_set(&m->dl_tone, t, fs); }
    }
    if (dl_target > (float)(m->dl_len - 4)) dl_target = (float)(m->dl_len - 4);
    m->dl_fb.tgt = clampf(pv[P_DL_FB], 0.0f, 0.95f);
    float dl_mix = clampf(pv[P_DL_MIX], 0.0f, 1.0f);
    /* TAIL left the encoder triplet in BUILD9 (DIV took its place), so it is
       no longer mirrored in pval[]: read it from its port. */
    float tail_ms = clampf(*m->port[P_DL_TAIL], 0.0f, 10000.0f);
    float dl_smooth = 1.0f - f_exp(-1.0f / (0.050f * fs));
    float dl_gate_step = 1.0f / (0.005f * fs);
    float wet_up_step = 1.0f / (0.020f * fs);
    float wet_down_step = tail_ms > 0.5f ? 1.0f / (tail_ms * 0.001f * fs) : 0.0f;
    bool dl_on = m->fx_on[FX_DELAY] && live_delay;
    /* the three levels: chorus and tremolo ride their crossfade, the delay
       (never bypassed) glides to its level while on, back to 0 dB when off */
    m->lv_ch += 0.3f * (db2gain(clampf(m->pval[P_CH_LEVEL], -12.0f, 12.0f)) - m->lv_ch);
    m->lv_tr += 0.3f * (db2gain(clampf(m->pval[P_TREM_LEVEL], -12.0f, 12.0f)) - m->lv_tr);
    const float lv_dl_want = dl_on ? db2gain(clampf(m->pval[P_DL_LEVEL], -12.0f, 12.0f)) : 1.0f;
    const float lv_dl_step = 1.0f - f_exp(-1.0f / (0.030f * fs));
    /* tape wow (0.6 Hz, up to 1.2 ms) and flutter (7 Hz, up to 0.15 ms) */
    float wow_amt = clampf(*m->port[P_DL_WOW], 0.0f, 1.0f);
    float wow_dep = wow_amt * 0.0012f * fs, flt_dep = wow_amt * 0.00015f * fs;
    float wow_inc = 0.6f / fs, flt_inc = 7.0f / fs;

#ifdef MFX_DEBUG_STAGES
    for (int k = 0; k < 8; ++k) dbg_stage[k] = 0;
#endif
    for (uint32_t n = 0; n < nframes; ++n) {
        float x = in[n];
        STAGE(0, x);

        /* --- gate --- */
        if (gate_on) {
            float a = x < 0.0f ? -x : x;
            m->env += (a > m->env ? m->gate_att : m->gate_rel) * (a - m->env);
            if (m->gate_open) { if (m->env < gate_close) m->gate_open = false; }
            else              { if (m->env > gate_thr)   m->gate_open = true;  }
            float r = m->gate_open ? 1.0f : m->env / gate_close;
            if (r > 1.0f) r = 1.0f;                 /* threshold moved under a closed gate */
            m->gate_gain.tgt = m->gate_open ? 1.0f : r * r * r;
            x *= sm_run(&m->gate_gain);
        }

        /* The stages before the modulation effects, in an order each build
           chooses: the electric MFX drives an amp, MFX Acoustic corrects the
           pickup first and compresses before it drives. */
        float y = x, oct_wet = 0.0f;
        for (int st = 0; st < PRE_N; ++st) {
            switch (PRE_ORDER[st]) {
            case PRE_OCT: {
            /* --- octave down (BUILD57): it hears the clean guitar, as his
               plugin does; the guitar part goes on through the chain, the
               octave itself comes back AFTER the amp, so no cab or drive
               eats the bass --- */
            if (live_oct || m->xf_oct.pos > 0.0f) {
                (void)oe_sample(&m->oct, x);
                xfade_step(&m->xf_oct, xstep);
                oct_wet = xfade_mix(&m->xf_oct, 0.0f, m->oct.o_wet * TRIM_OCTAVE);
                x = xfade_mix(&m->xf_oct, x, m->oct.o_dry * TRIM_OCTAVE);
            }
                STAGE(1, x);
            } break;
            case PRE_FUZZ: {
            /* --- fuzz --- */
            if (live_fuzz || m->xf_fuzz.pos > 0.0f) {
                y = sat_run(&m->fuzz, x) * TRIM_FUZZ;
                xfade_step(&m->xf_fuzz, xstep);
                x = xfade_mix(&m->xf_fuzz, x, y);
            }
                STAGE(2, x);
            } break;
            case PRE_DRIVE: {
            /* --- drive --- */
            if (live_drive || m->xf_drive.pos > 0.0f) {
                y = sat_run(&m->drive, x) * TRIM_DRIVE;
                xfade_step(&m->xf_drive, xstep);
                x = xfade_mix(&m->xf_drive, x, y);
            }
                STAGE(3, x);
            } break;
            case PRE_SOLO: {
            /* --- solo: compressor -> body -> lift --- */
            if (live_solo || m->xf_solo.pos > 0.0f) {
                float a = x < 0.0f ? -x : x;
                m->cmp_env += (a > m->cmp_env ? m->cmp_att : m->cmp_rel) * (a - m->cmp_env);
    #ifdef MFX_FAST_CMP
                /* the gain reduction needs a log and an exp; its envelope takes
                   5 ms to move, so recomputing it every fourth sample (80 us)
                   and sliding in between costs a quarter */
                if (--m->cmp_cnt <= 0) {
                    m->cmp_cnt = 4;
                    float over_db = gain2db(m->cmp_env + 1e-9f) - m->solo_thr_db;
                    float target = over_db > 0.0f ? db2gain(-over_db * m->solo_slope) : 1.0f;
                    m->cmp_red_step = (target - m->cmp_red) * 0.25f;
                }
                m->cmp_red += m->cmp_red_step;
                float red = m->cmp_red;
    #else
                float over_db = gain2db(m->cmp_env + 1e-9f) - m->solo_thr_db;
                float red = over_db > 0.0f ? db2gain(-over_db * m->solo_slope) : 1.0f;
    #endif
                y = x * red * sm_run(&m->solo_makeup);
                y = bq_run(&m->body, y);
                y *= sm_run(&m->solo_level);
                xfade_step(&m->xf_solo, xstep);
                x = xfade_mix(&m->xf_solo, x, y * TRIM_SOLO);
            }
                STAGE(4, x);
            } break;
            case PRE_AMP: {
            /* --- the amp, where an amplifier belongs: after everything that
                   drives it, before the effects that would be saturated by it --- */
            if (m->amp_live || m->xf_amp.pos > 0.0f) {
                float ya = amp_run(&m->ampb, x);
                xfade_step(&m->xf_amp, xstep);
                x = xfade_mix(&m->xf_amp, x, ya * TRIM_AMP);
            }
            } break;
            }
        }
        x += oct_wet;                       /* the octave, past the amp */

        /* --- chorus: two voices, LFOs in opposite phase --- */
        if (live_chorus || m->xf_chorus.pos > 0.0f) {
        m->ch_buf[m->ch_w] = x;
        float lfo = f_sin_turn(m->ch_phase);
        m->ch_phase += ch_inc; if (m->ch_phase >= 1.0f) m->ch_phase -= 1.0f;
        float va = ring_read(m->ch_buf, m->ch_len, m->ch_w, ch_base_a + ch_mod * lfo);
        float vb = ring_read(m->ch_buf, m->ch_len, m->ch_w, ch_base_b - ch_mod * lfo);
        m->ch_w++; if (m->ch_w >= m->ch_len) m->ch_w = 0;
        float wet = lp1_run(&m->ch_lp, hp1_run(&m->ch_hp, 0.5f * (va + vb)));
        float mix = sm_run(&m->ch_mix);
        y = (x * (1.0f - 0.5f * mix) + wet * mix * 1.2f) * m->lv_ch;   /* 1.2: two voices partly cancel */
        xfade_step(&m->xf_chorus, xstep);
        x = xfade_mix(&m->xf_chorus, x, y * TRIM_CHORUS);
        }
        STAGE(5, x);

        /* --- tremolo: sine .. smoothed square, level-compensated --- */
        if (live_trem || m->xf_trem.pos > 0.0f) {
            float w = f_sin_turn(m->trem_phase);
            m->trem_phase += trem_inc; if (m->trem_phase >= 1.0f) m->trem_phase -= 1.0f;
            float sq = f_tanh(4.0f * w) * 1.0007f;                   /* tanh(4) ~ 0.9993 */
            float sh = sm_run(&m->trem_shape);
            float lfo = w + sh * (sq - w);                            /* -1..1 */
            float dp = sm_run(&m->trem_depth);
            float g = 1.0f - dp * (0.5f - 0.5f * lfo);                /* 1-dp .. 1 */
            g *= 1.0f / (1.0f - 0.5f * dp);                            /* mean back to unity */
            y = x * g * m->lv_tr;
            xfade_step(&m->xf_trem, xstep);
            x = xfade_mix(&m->xf_trem, x, y * TRIM_TREM);
        }
        STAGE(6, x);

        /* --- delay (never bypassed), soft-clipped feedback --- */
        if (!live_delay && m->dl_wet_gain <= 0.0f && m->dl_in_gain <= 0.0f) {
            out[n] = x;                      /* dead and silent: nothing to do */
            STAGE(7, out[n]);
            continue;
        }
        m->dl_time_smp += dl_smooth * (dl_target - m->dl_time_smp);
        m->wow_phase += wow_inc; if (m->wow_phase >= 1.0f) m->wow_phase -= 1.0f;
        m->flutter_phase += flt_inc; if (m->flutter_phase >= 1.0f) m->flutter_phase -= 1.0f;
        float rpos = m->dl_time_smp + wow_dep * f_sin_turn(m->wow_phase) + flt_dep * f_sin_turn(m->flutter_phase);
        if (rpos < 4.0f) rpos = 4.0f;
        float dly = ring_read(m->dl_buf, m->dl_len, m->dl_w, rpos);

        if (dl_on) { m->dl_in_gain += dl_gate_step; if (m->dl_in_gain > 1.0f) m->dl_in_gain = 1.0f; }
        else       { m->dl_in_gain -= dl_gate_step; if (m->dl_in_gain < 0.0f) m->dl_in_gain = 0.0f; }

        float fbv = f_tanh(lp1_run(&m->dl_tone, dly) * sm_run(&m->dl_fb));
        m->dl_buf[m->dl_w] = x * m->dl_in_gain + fbv;
        m->dl_w++; if (m->dl_w >= m->dl_len) m->dl_w = 0;

        if (dl_on || wet_down_step <= 0.0f) {
            if (m->dl_wet_gain < dl_mix) {
                m->dl_wet_gain += wet_up_step; if (m->dl_wet_gain > dl_mix) m->dl_wet_gain = dl_mix;
            } else if (m->dl_wet_gain > dl_mix) {
                m->dl_wet_gain -= wet_up_step; if (m->dl_wet_gain < dl_mix) m->dl_wet_gain = dl_mix;
            }
        } else {
            m->dl_wet_gain -= wet_down_step * dl_mix;
            if (m->dl_wet_gain < 0.0f) m->dl_wet_gain = 0.0f;
        }

        m->lv_dl += lv_dl_step * (lv_dl_want - m->lv_dl);
        float o = (x * (1.0f - DELAY_DRY_DIP * m->dl_in_gain) + dly * m->dl_wet_gain) * m->lv_dl;
        /* The reverb, last: a room around everything, delay repeats included.
           Switching it off stops FEEDING it; what already rings is left to die
           away on its own, like a real room — it used to be cut in half a
           second. The feed and the dry path glide, so nothing clicks. */
        {
            const float mix = clampf(m->pval[P_RV_MIX], 0.0f, 1.0f);
            const bool rv_play = m->rev_on && m->rev_live;
            const float want_in  = rv_play ? 1.0f : 0.0f;
            const float want_dry = rv_play ? (1.0f - mix * mix) : 1.0f;
            const float glide = xstep > 0.0f ? xstep : 1.0f;
            m->rev_in  += clampf(want_in  - m->rev_in,  -glide, glide);
            m->rev_dry += clampf(want_dry - m->rev_dry, -glide, glide);
            if (m->rev_live || m->rev_in > 0.0f) {
                const float wet = rv_wet(&m->revb, o * m->rev_in);
                o = (o * m->rev_dry + wet * mix * 1.2f * rev_gain) * (1.0f + REVERB_LIFT * m->rev_in);
            }
        }
        /* soft ceiling: six blocks stacked can exceed full scale; bend
           above 0.7, never reach 1.0 (EQ10's limiter, threshold 0.7) */
        float ao = o < 0 ? -o : o;
        if (ao > 0.7f) { float over = (ao - 0.7f) / 0.3f; ao = 0.7f + 0.3f * f_tanh(over); o = o < 0 ? -ao : ao; }
        out[n] = o;
        STAGE(7, out[n]);
    }

screen:
    /* --- the drawn screen: its own pace, its own budget (TRIO's) --- */
    {
        const int vis = screen_drawn(m);
        if (!vis && m->scr.was_visible) {
            /* it went away: the firmware's screen starts again from nothing */
            for (int i = 0; i < N_DISP; ++i) { forget_cache(&m->disp[i]); m->disp[i].led_dirty = true; }
            m->display_dirty = true;
        }
        m->scr.was_visible = vis;
        /* nothing stale on the next showing: each screen forgets its banner when it goes */
        if (!ms_visible(&m->scr)) { m->scr.msg_t = 0.0; m->scr.p2_t = 0.0; }
        if (!ms_visible(&m->scr2)) { m->scr2.msg_t = 0.0; m->scr2.p2_t = 0.0; }
        if (ms_visible(&m->scr)) ms_tick(&m->scr, m, (double)nframes / (double)fs);
        if (ms_visible(&m->scr2)) { m->scr2_seen = true; ms_tick(&m->scr2, m, (double)nframes / (double)fs); }
    }
    /* --- the same screen on the web page: fast while the page beats --- */
    {
        const double dt = (double)nframes / (double)fs;
        const double period = wm_watched(&m->web, *m->port[P_WEB_WATCH], dt) ? WM_FAST_S : WM_SLOW_S;
        m->web_since_drawn += dt;
        if (!ms_visible(&m->scr) && m->web_since_drawn >= period) {
            ms_render(&m->scr, m);
            m->web_since_drawn = 0.0;
        }
        wm_send(&m->web, m->scr.web, &m->port[P_SCR0], dt, period);
    }
    sync_on_ports(m);                /* what this block switched: the host's buttons follow */

    /* --- HMI, paced at ~25 Hz --- */
    m->tick_acc += nframes;
    if (m->tick_acc >= m->tick_smp) {
        m->tick_acc = 0;
        m->budget += SCREEN_RATE * (float)m->tick_smp / fs;
        if (m->budget > SCREEN_BURST) m->budget = SCREEN_BURST;
        if (m->display_dirty) { render_displays(m); m->display_dirty = false; }

        m->refresh_acc += m->tick_smp;
        if (m->refresh_acc >= (uint32_t)(0.5f * fs)) {
            m->refresh_acc = 0;
            forget_cache(&m->disp[m->refresh_idx]);
            m->refresh_idx = (m->refresh_idx + 1) % N_DISP;
        }
        m->led_acc += m->tick_smp;
        if (m->led_acc >= (uint32_t)fs) {
            m->led_acc = 0;
            for (int i = 0; i < N_DISP; ++i)
                if (!m->disp[i].led_blink && m->disp[i].led_colour != LV2_HMI_LED_Colour_Off)
                    m->disp[i].led_dirty = true;   /* blinking ones excluded, dark ones have nothing to lose */
        }
        if (m->freeze_smp) {
            m->freeze_smp = m->freeze_smp > m->tick_smp ? m->freeze_smp - m->tick_smp : 0;
            if (!m->freeze_smp)                   /* popup gone: rebuild the whole screen */
                for (int i = 0; i < N_DISP; ++i) forget_cache(&m->disp[i]);
        }
        /* The encoders you are about to turn go first. Changing effect
           rewrites six encoders — some two dozen messages at 25 a second —
           and in table order the first three came last, so the knob under
           your hand lagged almost a second behind. */
        static const int ORDER[N_DISP] = {
            D_NAV, D_VALIDATE,                   /* what the foot is about to do: first */
            D_ENC1, D_ENC2, D_ENC3,              /* then the knobs under your hand */
            D_ENC4, D_ENC5, D_ENC6,
            D_SELECT, D_DRIVE, D_FUZZ, D_CHORUS, D_DELAY, D_SOLO, D_TREM, D_OCTAVE
        };
        for (int k = 0; k < N_DISP; ++k) send_display(m, &m->disp[ORDER[k]]);
        if (m->popup_pending) {                   /* labels first, popup after */
            bool pending_text = false;
            for (int i = 0; i < N_DISP; ++i) {
                const Disp *d = &m->disp[i];
                if (d->addr && (strcmp(d->label, d->c_label) || strcmp(d->value, d->c_value))) pending_text = true;
            }
            if (pending_text && ++m->popup_wait_ticks < 6 && !screen_drawn(m)) goto after_popup;   /* let the faces go out first */
            m->popup_pending = false;
            if (screen_drawn(m)) goto after_popup;       /* drawn as a banner instead */
            m->hmi->popup_message(m->hmi->handle, m->popup_addr, LV2_HMI_Popup_Style_Normal,
                                  m->popup_title, m->popup_body);
            m->freeze_smp = (uint32_t)(POPUP_FREEZE_S * fs);
        }
    after_popup: ;
    }
    *m->port[P_DL_TIME_OUT] = m->dl_time_target_ms;
    mc_feedback(m);                             /* its clock is the start of the block, as the B77's */
    *m->port[P_MC_DIAG] = (float)m->mc6.sent;   /* counted in the block that sent */
    m->now += nframes;

    m->cpu_nframes = nframes;
    { bool show = *m->port[P_CPU_SHOW] > 0.5f;
      if (show != m->cpu_show) { m->cpu_show = show; m->display_dirty = true; } }
    if (t_enter > 0.0) {
        const double d = now_us() - t_enter;
        if (d >= 0.0 && d < 1e6) m->cpu_us += 0.02 * (d - m->cpu_us);   /* ~50 blocks */
    }
    /* while it is shown, keep the figure moving on the screen */
    /* Twice a second is plenty for a number you read, and it matters: a
       figure that changed every 40 ms ate the whole screen budget and the
       third encoder was never served — it kept showing the old parameter. */
    if (m->cpu_show || (m->sel == SLOT_TUNER && !m->tuner_on)) {
        m->cpu_acc += nframes;
        if (m->cpu_acc >= (uint32_t)(0.5f * m->fs)) { m->cpu_acc = 0; m->display_dirty = true; }
    } else {
        m->cpu_acc = 0;
    }
    *m->port[P_CPU_OUT] = (float)m->cpu_us;
}

static void cleanup(LV2_Handle inst)
{
    Mfx *m = (Mfx *)inst;
    if (!m) return;
    if (m->amp && mfx_amp_destroy) mfx_amp_destroy(m->amp);
    if (m->tuner) tuner_free(m->tuner);
    rv_free(&m->revb);
    sp_free(&m->splice);
    free(m->ch_buf); free(m->dl_buf); free(m->oct_buf); free(m);
}

/* the host's thread: only the handle is published, run() does the rest */
static void widget_shown(LV2_Handle h, const char *symbol, ALABS_HMI_Widget w, const ALABS_HMI_WidgetArea *area)
{
    Mfx *m = (Mfx *)h;
    if (!m || !symbol) return;
    if (!strcmp(symbol, MS_SYMBOL)) ms_shown(&m->scr, w, area);
    else if (!strcmp(symbol, MS_SYMBOL2)) ms_shown(&m->scr2, w, area);
}
static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget w)
{
    Mfx *m = (Mfx *)h;
    if (m) { ms_hidden(&m->scr, w); ms_hidden(&m->scr2, w); }
}
static const ALABS_HMI_WidgetNotification widget_notif = {
    sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden
};

static const void *extension_data(const char *uri)
{
    if (!strcmp(uri, ALABS_HMI__WidgetNotification)) return &widget_notif;
    if (!strcmp(uri, LV2_HMI__PluginNotification)) return &hmi_notif;
    if (!strcmp(uri, LV2_STATE__interface)) return &STATE_IFACE;
    return NULL;
}

static const LV2_Descriptor descriptor = {
    MFX_URI, instantiate, connect_port, activate, run, NULL, cleanup, extension_data
};

LV2_SYMBOL_EXPORT const LV2_Descriptor *lv2_descriptor(uint32_t index)
{
    return index == 0 ? &descriptor : NULL;
}

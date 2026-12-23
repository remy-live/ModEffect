/* TRIO ECRAN - percussion at the foot, four ways, on two footswitches.
 *
 * The switch that PLAYS is hit_l (or sw2, the same switch as a generic
 * control); the switch that CHOOSES is hit_r (or sw1). On the pedal the
 * choosing one sits on the left, and the screen draws them that way.
 *
 *  PERCU     play = the sound               choose, short = the next sound
 *            choose held 1.5 s = PAIR, a sound a foot. The first time the two
 *            sounds are chosen (each foot steps its own; hold either = LOCK);
 *            after that the locked pair comes back. In the pair: choose held
 *            = choose again, play held = back to one sound (SOLO).
 *  SEQ       choose: two clicks give the tempo, the second is beat 1
 *            play = lays the sound down      choose, short = the next sound
 *            play held = undo / redo the lane of the sound
 *            choose held 1.5 s = TRANSPORT: play = stop / play (play held from
 *            a stop = clear everything), choose = save into the favourite the
 *            encoder points at (twice: ask, then write); held again = EDIT.
 *  RHYTHMS   choose: two clicks give the tempo and start
 *            play = start / stop             choose = the next style
 *            choose held 1.5 s = a PAIR of styles: play browses, choose takes
 *            STYLE 1 then STYLE 2; then play = the first, choose = the second.
 *  FAVS      the same with the favourites saved from SEQ.
 *
 * The choosing switch decides at RELEASE, by how long it was held: under
 * 1.5 s the short action, from 1.5 s the long one, from 3 s the next mode,
 * over 5 s nothing. While it is held the screen says what letting go would
 * do (trio-screen.h). A switch that HITS acts at the press: the sound cannot
 * wait - so the short press of the choosing switch, where it makes a sound
 * heard (the next sound, the tempo click), is done at the press, and a long
 * hold begins by it. That is wanted.
 *
 * The machine: libc only, no allocation and no unbounded loop in run(), the
 * text screen in ASCII capitals, one write a widget a pass, the gauge sent as
 * soon as a control is assigned, null capabilities read as "everything".
 *
 * Build 49 is build 47 (installed on the Dwarf, 2026-11-23) written again
 * from build 38's source and from what build 47 does: see ../NOTES.md.
 * Its one addition: the locked pair of PERCU is kept with the pedalboard.
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

#include "lv2/core/lv2.h"
#include "lv2/lv2-hmi.h"
#include "lv2/atom/atom.h"
#include "lv2/atom/forge.h"
#include "lv2/atom/util.h"
#include "lv2/midi/midi.h"
#include "lv2/urid/urid.h"
#include "lv2/state/state.h"
#include "perc_kit.h"
#include "lv2/control-input-port-change-request.h"
#include "trio-screen-types.h"

__attribute__((used)) static const volatile char BUILD_TAG[] =
    "BUILD_TAG=TRIOECRAN_BUILD49_AARCH64_20261223";

#define G_NLANES 6
#define TRIO_URI "http://moddevices.com/plugins/remy/trio-ecran"   /* BUILD36 : plugin a part */

/* ---------------- ports ----------------
   BUILD34 : ordre REFAIT a neuf autour du kit choisi dans l'atelier (16 sons).
   Les reglages generaux d'abord, puis un bloc de 6 ports par son, dans l'ordre
   du kit, puis les sorties de l'ecran web. Tout ajout futur : a la fin. */
enum {
    P_IN = 0,
    P_OUT,
    P_MASTER,
    P_HIT_L,          /* the switch that plays */
    P_HIT_R,          /* the switch that chooses */
    P_MODE,           /* encodeur, 4 scalePoints : le firmware l'affiche */
    P_TEMPO,          /* encodeur SANS scalePoint : porte la grille et la barre */
    P_SND_L,          /* encodeur, un scalePoint par son */
    P_SND_R,          /* encodeur, un scalePoint par son (mode paire) */
    P_STYLE,          /* encodeur, scalePoints */
    P_BARS,
    P_METRO,
    P_SIG_NUM,
    P_SIG_DEN,
    P_FAV_SLOT,       /* encodeur FAVORI 1-8, sans scalePoint (le plugin ecrit) */
    P_SEL_INST,       /* naviguer dans les percussions */
    P_SEL_ON,         /* l'inclure ou non dans le cycle */
    P_SEL_VOL,        /* son volume, lu AU CRAN */
    P_PERC_MIDI,      /* envoyer la percussion en MIDI */
    P_ACC_ON,         /* accompagnement d'accords */
    P_KEY,            /* 0-11 majeur, 12-23 mineur */
    P_ACC_STYLE,
    P_ACC_VOICING,
    P_ACC_COLOR,      /* triade, 7e, 9e, sus4 */
    P_ACC_HOLD,       /* mesures par accord */
    P_SYNC,           /* BUILD35 : synchro looper - AUTO, x1/2, x1, x2, OFF */
    P_MIDI_PERC,      /* sorties MIDI */
    P_MIDI_CHORD,
    P_CLK_MIDI,       /* BUILD35 : entree horloge MIDI */
    P_CLK_CV,         /* BUILD35 : entree rampe CV 0-10 V par tour de boucle */
    P_SND_BASE,       /* par son : pad, VOL, PITCH, DECAY, TONE, muet */
    /* SORTIES lues par l'ecran vivant du GUI web (monitoredOutputs) */
    P_G_MODE = P_SND_BASE + KIT_N * 6,
    P_G_STATE,        /* running | sub<<1 | tempo_set<<3 | learn<<4 */
    P_G_STEP,         /* pas dans la mesure affichee, -1 a l'arret */
    P_G_BAR,          /* mesure affichee */
    P_G_GEOM,         /* spbar | spb<<6 | bars<<9 */
    P_G_INST,
    P_G_INST_R,
    P_G_SEL,          /* son propose en choix, -1 sinon */
    P_G_BPM,
    P_G_CHORD,        /* root + 12*q + 48*couleur, -1 sans accord */
    P_G_HITS,         /* compteurs d'appuis : gauche | droit<<8 */
    P_G_LANE,         /* 6 pistes x (son, pas 0-23, pas 24-47) */
    P_G_STYLE = P_G_LANE + G_NLANES * 3,   /* style joue */
    P_G_STYLE_A,      /* paire de styles : gauche */
    P_G_STYLE_B,      /* paire de styles : droite */
    P_G_FAV,          /* favori joue */
    P_G_FAV_SEL,      /* favori choisi a l'encodeur */
    P_G_FAV_USED,     /* masque des 8 cases pleines */
    P_G_FAV_A,
    P_G_FAV_B,
    P_G_FAV_GEOM,     /* num | den<<4 | bars<<8 du favori choisi */
    P_G_SYNC,         /* BUILD35 : 0 seul, 1 MIDI, 2 CV */
    /* BUILD38 : les cinq commandes generiques, A LA FIN. On les assigne une
       fois ; la navigation est dans le code et l'ecran dit ce qu'elles font. */
    P_SW1,            /* = hit_r, the switch that chooses */
    P_SW2,            /* = hit_l, the switch that plays */
    P_ENC1,           /* choisit un reglage, lu au cran */
    P_ENC2,           /* regle sa valeur */
    P_ENC3,           /* le tempo */
    /* le nom de la page, tape sur la page web : un caractere par port */
    P_PN_SHOW,
    P_PN1_0,
    P_PN1_15 = P_PN1_0 + 15,
    P_COUNT
};
enum { SY_AUTO = 0, SY_HALF, SY_ONE, SY_DOUBLE, SY_OFF };

const char* const trio_port_symbols[] = {
    "in", "out", "master", "hit_l", "hit_r", "mode", "tempo",
    "snd_l", "snd_r", "style", "bars", "metro_level"
};
const int trio_n_fixed = 12;
const int trio_n_ports = P_COUNT;

/* ---------------- modes ---------------- */
enum { M_PERCU = 0, M_SEQ, M_RYTHME, M_FAV };   /* BUILD28 : mode 4 FAVORIS */
#define NFAV 8
static const char* const FAV_NAMES[NFAV] = { "FAV 1", "FAV 2", "FAV 3", "FAV 4", "FAV 5", "FAV 6", "FAV 7", "FAV 8" };
enum { SUB_MAIN = 0, SUB_PAIRE, SUB_TRANSPORT, SUB_SELECT };

#define STEPS_PER_BAR 16          /* la mesure des STYLES reste en 4/4 */
#define MAX_BARS      8
#define MAX_SPBAR     48          /* 12 temps de noire au plus */
#define MAX_STEPS     (MAX_BARS * MAX_SPBAR)
#define NUM_VOICES    12
#define NSND          KIT_N       /* BUILD34 : le kit de l'atelier, 16 sons (16 bits des styles) */
#define DISP_COLS     8
#define LONG_S        1.5         /* seuil d'appui long */
#define LONG_CEIL_S   5.0
/* Three messages build 47 still said in French. The bench builds with
   -DTRIO_WORDS_B47 to say them as it does, so that everything else can be
   compared to the pixel. */
#ifdef TRIO_WORDS_B47
#define WORD_SAVE     "SAUVER?"
#define WORD_REPLACE  "ECRASE?"
#define WORD_ALONE    "SEUL"
#else
#define WORD_SAVE     "SAVE?"        /* first press of SAVE on an empty favourite */
#define WORD_REPLACE  "REPLACE?"     /* ... on one that is taken */
#define WORD_ALONE    "ALONE"        /* the looper's clock is gone: TRIO goes on by itself */
#endif
#define MODE_S        3.0         /* right switch held this long : next mode at release */
#define HINT_S        0.25        /* the screen says what release will do from here */
/* what the right switch held would do if let go now */
enum { RS_NONE = 0, RS_LONG, RS_MODE, RS_SHORT };
#define METRO_STRONG  12          /* COWBELL : le temps 1 */
#define METRO_WEAK    5           /* SIDESTK : les autres temps */

/* --- accompagnement --------------------------------------------------- */
#define NKEYS      24             /* douze majeures puis douze mineures */
#define NVOICING   8
#define CHORD_VOICES 6   /* jusqu'a la neuvieme, plus une basse */

/* note GM de chaque son de percussion */
static const uint8_t PERC_GM[NSND] = {
    36, 35, 41,         /* kick, kick acoustique, stomp (« low floor tom ») */
    38, 37, 75, 62,     /* snare, rim, sidestick (« claves »), slap (« mute hi conga ») */
    54, 54, 70,         /* tambourins, maraca */
    42, 44, 56, 49,     /* hat, hat lo-fi (pedale), cowbell, crash */
    39, 31              /* clap, doigts (« sticks », GM2) */
};

/* Un accord : decalage de la fondamentale, et sa fonction.
   La fonction decide la septieme : majeure, mineure ou de dominante. */
enum { Q_MAJ = 0, Q_MIN = 1, Q_DOM = 2, Q_DIM = 3 };
typedef struct { uint8_t root; uint8_t q; } Chord;

#define GRID_MAX 12
typedef struct {
    const char* name;
    uint8_t len;
    Chord maj[GRID_MAX];
    Chord min[GRID_MAX];
} Grid;

#define I_   {0,Q_MAJ}
#define I7   {0,Q_DOM}
#define i_   {0,Q_MIN}
#define bII  {1,Q_MAJ}
#define II_  {2,Q_MIN}
#define II7  {2,Q_DOM}
#define iii_ {4,Q_MIN}
#define III_ {3,Q_MAJ}
#define III7 {4,Q_DOM}
#define IV_  {5,Q_MAJ}
#define IV7  {5,Q_DOM}
#define iv_  {5,Q_MIN}
#define dIV  {6,Q_DIM}
#define V_   {7,Q_MAJ}
#define V7   {7,Q_DOM}
#define v_   {7,Q_MIN}
#define VI_  {8,Q_MAJ}
#define VI7  {9,Q_DOM}
#define vi_  {9,Q_MIN}
#define VII_ {10,Q_MAJ}
#define viid {11,Q_DIM}

/* Les suites classiques. Sans elles on tourne sur deux accords. */
static const Grid GRIDS[] = {
  { "POP",    4, { I_, V_, vi_, IV_ },            { i_, VI_, III_, VII_ } },
  { "DOOWOP", 4, { I_, vi_, IV_, V_ },            { i_, VI_, iv_, V_ } },
  { "BOSSA",  4, { II_, V7, I_, I_ },             { II_, V7, i_, i_ } },
  { "ROCK",   4, { I_, I_, IV_, V_ },             { i_, i_, VI_, VII_ } },
  { "BALLAD",4, { I_, vi_, IV_, V_ },            { i_, VI_, III_, VII_ } },
  { "ANDALUS",4, { I_, VII_, VI_, V_ },           { i_, VII_, VI_, V_ } },
  { "AXE 2",  4, { vi_, IV_, I_, V_ },            { i_, VI_, III_, VII_ } },
  { "AXE 3",  4, { IV_, I_, V_, vi_ },            { VI_, III_, VII_, i_ } },
  { "AXE 4",  4, { V_, vi_, IV_, I_ },            { VII_, i_, VI_, III_ } },
  { "DORIAN", 2, { i_, IV_ },                     { i_, IV_ } },
  { "MIXO",   2, { I7, VII_ },                    { i_, VII_ } },
  { "ANATOLE",8, { I_, vi_, II_, V7, I_, vi_, II_, V7 },
                 { i_, VI_, II_, V7, i_, VI_, II_, V7 } },
  { "PACHELB",8, { I_, V_, vi_, iii_, IV_, I_, IV_, V_ },
                 { i_, VII_, VI_, III_, iv_, i_, iv_, V_ } },
  { "AUTUMN",8, { II_, V7, I_, IV_, viid, III7, vi_, vi_ },
                 { II_, V7, i_, iv_, viid, III7, i_, i_ } },
  { "BLUES", 12, { I7, I7, I7, I7, IV7, IV7, I7, I7, V7, IV7, I7, V7 },
                 { i_, i_, i_, i_, iv_, iv_, i_, i_, v_, iv_, i_, v_ } },
  { "BLUESQ",12, { I7, IV7, I7, I7, IV7, IV7, I7, I7, V7, IV7, I7, V7 },
                 { i_, iv_, i_, i_, iv_, iv_, i_, i_, v_, iv_, i_, v_ } },
  { "BLUESJZ",12,{ I7, IV7, I7, I7, IV7, dIV, I7, VI7, II_, V7, I7, V7 },
                 { i_, iv_, i_, i_, iv_, dIV, i_, VI7, II_, V7, i_, V7 } },
  { "BLUESMI",12,{ i_, iv_, i_, i_, iv_, iv_, i_, i_, VI_, V7, i_, V7 },
                 { i_, iv_, i_, i_, iv_, iv_, i_, i_, VI_, V7, i_, V7 } }
};
#define NACC ((int)(sizeof(GRIDS) / sizeof(GRIDS[0])))

static const char* const KEY_NAME[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

/* ---------------- styles de la facon 3 ---------------- */
#define NSTYLES 24
typedef struct { const char* name; uint16_t pat[STEPS_PER_BAR]; } Style;
/* un bit par son : bit n = KIT[n]. BUILD34 : les roles du kit d'origine
   passent aux sons de l'atelier - SHAKER -> MARACA, CLAVE -> SIDESTICK,
   CONGA -> TAMBOURIN 2, COWBELL -> cowbell AVL ; le CAJON se partage entre
   SLAP (frappes claquees) et KICK AC (la basse du cajon). */
#define B(n) (uint16_t)(1u << (n))
#define KICK   B(0)
#define KICKAC B(1)
#define STOMP  B(2)
#define SNARE  B(3)
#define RIM    B(4)
#define CLAVE  B(5)    /* SIDESTK */
#define SLAP   B(6)
#define TAMBO  B(7)
#define CONGA  B(8)    /* TAMB 2 */
#define SHAKER B(9)    /* MARACA */
#define HAT    B(10)
#define HATLO  B(11)
#define COWB   B(12)
#define CRASH  B(13)
#define CLAP   B(14)
#define DOIGTS B(15)

static const Style STYLES[NSTYLES] = {
  { "ROCK", { KICK|SHAKER,0,SHAKER,0, SNARE|SHAKER,0,SHAKER,0,
              KICK|SHAKER,0,KICK|SHAKER,0, SNARE|SHAKER,0,SHAKER,0 } },
  { "BALLAD", { KICK,0,0,0, SNARE,0,0,0, KICK,0,0,0, SNARE,0,RIM,0 } },
  { "BOSSA", { KICK|SHAKER,0,SHAKER,0, RIM|SHAKER,0,SHAKER,RIM,
               KICK|SHAKER,0,SHAKER,0, RIM|SHAKER,0,SHAKER,0 } },
  { "FUNK", { KICK|SHAKER,0,SHAKER,0, SNARE|SHAKER,0,SHAKER,RIM,
              SHAKER,0,KICK|SHAKER,0, SNARE|SHAKER,0,KICK|SHAKER,0 } },
  { "WALTZ", { KICK,0,0,0, SLAP,0,0,0, SLAP,0,0,0, 0,0,0,0 } },
  { "CAJON", { KICKAC|SHAKER,0,SHAKER,0, SLAP|TAMBO,0,SHAKER,0,
               KICKAC|SHAKER,0,KICKAC,0, SLAP|TAMBO,0,SHAKER,0 } },
  { "POP", { KICK|SHAKER,0,SHAKER,0, SNARE|SHAKER,0,SHAKER,0,
             KICK|SHAKER,0,SHAKER,KICK, SNARE|SHAKER,0,SHAKER,0 } },
  { "HARDROCK", { KICK|SHAKER,0,KICK|SHAKER,0, SNARE|SHAKER,0,SHAKER,0,
                  KICK|SHAKER,0,KICK|SHAKER,0, SNARE|SHAKER,0,SHAKER,SNARE } },
  { "SLOWROCK", { KICK|SHAKER,0,0,SHAKER, 0,0,SNARE|SHAKER,0,
                  KICK|SHAKER,0,KICK,SHAKER, 0,0,SNARE|SHAKER,0 } },
  { "SHUFFLE", { KICK|SHAKER,0,0,SHAKER, SNARE|SHAKER,0,0,SHAKER,
                 KICK|SHAKER,0,KICK,SHAKER, SNARE|SHAKER,0,0,SHAKER } },
  { "DISCO", { KICK|SHAKER,0,TAMBO,0, KICK|SNARE|SHAKER,0,TAMBO,0,
               KICK|SHAKER,0,TAMBO,0, KICK|SNARE|SHAKER,0,TAMBO,SHAKER } },
  { "REGGAE", { SHAKER,0,0,0, KICK|RIM|SHAKER,0,0,0,
                SHAKER,0,0,0, KICK|RIM|SHAKER,0,SHAKER,0 } },
  { "SAMBA", { KICK|SHAKER,0,SHAKER,CONGA, SHAKER,0,KICK|SHAKER,0,
               CONGA|SHAKER,0,SHAKER,KICK, SHAKER,0,CONGA|SHAKER,SHAKER } },
  { "MARCH", { KICK|SNARE,0,SNARE,0, SNARE,0,SNARE,0,
                KICK|SNARE,0,SNARE,0, SNARE,SNARE,SNARE,SNARE } },
  { "COUNTRY", { KICK|SHAKER,0,SHAKER,0, RIM|SHAKER,0,SHAKER,0,
                 KICK|SHAKER,0,SHAKER,0, RIM|SHAKER,0,SHAKER,KICK } },
  { "FOLK", { STOMP|SHAKER,0,SHAKER,0, TAMBO|SHAKER,0,SHAKER,0,
              STOMP|SHAKER,0,SHAKER,0, TAMBO|SHAKER,0,SHAKER,TAMBO } },
  { "SKA", { KICK,0,SHAKER,0, RIM,0,SHAKER,0, KICK,0,SHAKER,0, RIM,0,SHAKER,0 } },
  { "TWIST", { KICK|SHAKER,0,SHAKER,KICK, SNARE|SHAKER,0,SHAKER,0,
               KICK|SHAKER,0,SHAKER,KICK, SNARE|SHAKER,0,SHAKER,SNARE } },
  { "BOLERO", { KICK,0,CONGA,0, CONGA,0,CONGA,CONGA, KICK,0,CONGA,0, CONGA,CONGA,CONGA,0 } },
  { "RUMBA", { KICK|CLAVE,0,0,CLAVE, 0,0,CLAVE,0, 0,CLAVE,0,0, CLAVE|KICK,0,CONGA,0 } },
  { "CHACHA", { KICK|COWB,0,SHAKER,0, CONGA|COWB,0,SHAKER,CONGA,
                KICK|COWB,0,SHAKER,0, CONGA|COWB,CONGA,SHAKER,CONGA } },
  { "TANGO", { KICK|SLAP,0,0,0, KICK,0,0,0, KICK|SLAP,0,0,0, KICK,0,SLAP,0 } },
  { "BLUESSH", { KICK|SHAKER,0,0,SHAKER, SNARE|SHAKER,0,0,SHAKER,
                 KICK|SHAKER,0,0,SHAKER|KICK, SNARE|SHAKER,0,0,SHAKER } },
  { "BOOMBAP", { KICK|SHAKER,0,SHAKER,0, SNARE|SHAKER,0,SHAKER,KICK,
                 SHAKER,KICK,SHAKER,0, SNARE|SHAKER,0,SHAKER,0 } }
};

/* ---------------- voix ---------------- */
typedef struct {
    const int16_t* pcm;
    int   len;
    double phase;
    double inc;
    float env, decay_k, gain, tone_a, tone_z;
    int   active;
    uint64_t age;
} Voice;

typedef struct {
    LV2_HMI_Addressing addr;
    uint32_t caps;
    int used;
} Widget;

typedef struct {
    const float* in;
    float* out;
    int out_ok;
    const float* ctl[P_COUNT];
    float neutral;

    double sr;

    int mode, sub, pend_mode;
    int inst_l, inst_r;          /* sons des deux pieds en mode paire */
    int style;
    int running;
    int tempo_set;
    float tempo;                 /* BPM interne, prioritaire sur le port */
    float tempo_port_prev, mode_port_prev, sndl_prev, sndr_prev, style_prev;
    int ports_seen;

    uint8_t pattern[NSND][MAX_STEPS];
    uint8_t skip_once[NSND][MAX_STEPS];  /* deja sonne a l'appui */
    double step_pos;
    int cur_step, total_steps;
    int spb, spbar;              /* pas par temps, pas par mesure */
    double spstep;
    int learn;                   /* 0 rien, 1 un coup donne, 2 tempo connu */
    double learn_t0;

    /* gestes */
    float prev_l, prev_r;
    double held_r, held_l;
    int r_stage;                 /* what letting go of the right switch would do now */
    float r_fill;                /* how far the hold has gone toward the next level */
    int fired_l;
    double now_s, tap_last;
    int tap_n;
    double tap_iv[3];

    /* ecran */
    LV2_HMI_WidgetControl* hmi;
    Widget w[P_COUNT];
    float* gout[P_COUNT];        /* sorties de l'ecran web, NULL si non branchees */
    int hits_l, hits_r;
    float pad_prev[NSND];   /* front montant des declencheurs */
    uint8_t rr[NSND];       /* alternance des sons a deux coups */
    double g_beat_t;             /* minuterie du battement d'ecran */
    char c_label[P_COUNT][16], c_value[P_COUNT][16], c_unit[P_COUNT][16];
    double since_ind, since_cycle, since_refresh;
    int ind_sent, led_dirty, led_rearm;
    const char* msg;
    double msg_t;
    int led_beat;                /* un temps vient de tomber */
    int beat_strong;
    int countin;                 /* mesures de decompte restantes */
    int posed_at;                /* pas ou l'on vient de poser, pour l'afficher */
    double posed_t;
    int sel_stage, sel_val;      /* choix des deux sons, facon MFX */
    int loop_mode;               /* la boucle qui joue : M_SEQ ou M_RYTHME (garde en PERCU) */
    int lock;                    /* PERCU : a pair has been locked */
    int lock_l, lock_r;          /* the locked pair */
    int style_a, style_b, style_before;   /* paire de styles du mode RYTHMES */
    int r_defer;                 /* le droit attend-il le relache ? fige a l'appui */
    /* BUILD28 : favoris, sauves dans l'etat de la pedalboard */
    struct {
        uint8_t used, num, den, bars;
        float tempo;                     /* garde pour l'affichage : on joue au tempo du moment */
        uint8_t pat[NSND][MAX_STEPS];
    } fav[NFAV];
    int fav_cur, fav_sel, fav_a, fav_b;
    float fav_prev;
    double save_arm_t;           /* premier appui SAUVER : il faut confirmer */
    LV2_URID urid_favs, urid_pair, urid_chunk;
    /* Etat interne des percussions : c'est LUI qui fait foi. Les ports par
       son et les trois encodeurs de selection l'alimentent, chacun quand il
       bouge - un plugin ne pouvant pas ecrire ses propres ports d'entree. */
    uint8_t inst_mute[NSND];
    float   inst_vol[NSND];
    float   mute_prev[NSND], vol_prev[NSND];
    float   sel_inst_prev, sel_on_prev, sel_vol_prev;
    int     sel_cur;
    double  sel_show;
    int prov_inst, prov_step;    /* coup pose par l'appui en cours */
    int left_from_stop;
    int tap_count;               /* les frappes de tempo comptent les temps */
    double arm_at;                   /* depart arme au prochain temps 1 */
    double tempo_show;               /* affichage bref des BPM */
    uint8_t undo_buf[NSND][MAX_STEPS];
    uint8_t undo_has[NSND];
    int last_mode;

    Voice voices[NUM_VOICES];
    uint64_t age;

    /* reecriture des ports (extension kx) : l'interface web suit le pied */
    LV2_ControlInputPort_Change_Request* kx;
    int   kx_pending_port;
    float kx_pending_val;
    double kx_pending_t;
    /* lecture AU CRAN de sel_vol, recette EQ10 : cran appris, x5 en rapide */
    float notch;
    double last_detent_s;
    int   popup_done;
    int   addr_dirty;                /* un widget vient d'etre assigne : tout envoyer depuis run() */
    float sel_bar_shown;

    /* MIDI : deux sorties independantes */
    LV2_URID_Map* map;
    LV2_URID urid_midi;
    LV2_Atom_Sequence* seq_perc;
    LV2_Atom_Sequence* seq_chord;
    LV2_Atom_Forge forge_perc, forge_chord;
    LV2_Atom_Forge_Frame frame_perc, frame_chord;
    uint8_t chord_note[CHORD_VOICES];   /* notes tenues, 0 = libre */
    int     chord_off[CHORD_VOICES];    /* pas absolu ou les couper */
    int     chord_idx;
    int     acc_bar;        /* mesures ecoulees depuis le depart */
    int     last_bar_step, bar_seen;
    int     voice_center;   /* centre de gravite de l'accord precedent */

    /* BUILD35 : synchro externe. Le looper donne sa position en NOIRES
       depuis son depart ; TRIO en deduit la sienne, sans jamais deriver.
       Sans horloge, TRIO joue seul, comme avant. */
    const LV2_Atom_Sequence* clk_seq;
    const float* clk_cv;
    LV2_URID urid_atom_seq;
    double abs_n;            /* echantillons ecoules, compteur absolu */
    int    sync_src;         /* 0 seul, 1 MIDI, 2 CV : qui mene en ce moment */
    double ext_beat;         /* noires du looper depuis son depart */
    double ext_bpm;          /* tempo du looper */
    double ext_k;            /* multiplicateur, fige des que le tempo est connu */
    int    ext_k_set;
    /* MIDI */
    int    m_run, m_wait;    /* horloge qui tourne / Start recu, 1er tick attendu */
    int    m_stopped;        /* un Stop explicite vient d'arriver */
    long   m_tick, m_spp;    /* ticks depuis le depart, position annoncee */
    double m_last, m_per;    /* instant du dernier tick, echantillons par tick */
    /* CV */
    float  c_prev;
    int    c_run, c_seen;
    long   c_wraps;
    double c_last_move, c_wrap_at, c_per, c_slope;
    int    c_stopped_flag;
    int    sync_mode_prev;

    /* BUILD36 : l'ecran dessine, un widget plein ecran (aLabs HMI widgets).
       AUCUN port ajoute : il lit l'etat et le dessine. */
    TrioScreen scr;
    int    text_off;         /* les libelles du firmware sont suspendus */
    /* BUILD38 : navigation aux encodeurs */
    float  enc_prev[3], enc_notch[3];
    int    enc_init[3];
    double enc_ign[3];
    int    nav_sel, nav_snd;
    double nav_show;
    int    nav_sh_port;
    float  nav_sh_val, nav_bar_shown, nav_bar1_shown, nav_bar3_shown;
    double nav_sh_t;
} Trio;

/* ---------------- les sons ----------------
   BUILD34 : le kit choisi par Remy dans l'atelier (trio-kit.json), range par
   famille : KICK, KICK AC, STOMP | SNARE | RIM, SIDESTK, SLAP | TAMBOUR, TAMB 2,
   MARACA | HAT, HATLOFI, COWBELL, CRASH | CLAP, DOIGTS. Voir perc_kit.h. */
/* second coup, joue un coup sur deux (NULL = un seul coup) : aucun pour l'instant */
static const PercSample* const SND_RR[NSND] = { NULL };
static const PercSample* snd_of(int i)
{
    if (i < 0 || i >= NSND) i = 0;
    return &KIT[i];
}
/* BUILD34 : un bloc de 6 ports par son, dans l'ordre du kit */
static int pad_port(int i)      { return P_SND_BASE + i * 6; }
static int snd_port_base(int i) { return P_SND_BASE + i * 6 + 1; }   /* VOL, PITCH, DECAY, TONE */
static int mute_port(int i)     { return P_SND_BASE + i * 6 + 5; }

/* ---------------- petits utilitaires ---------------- */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static double fmod_pos(double x, double m)          /* sans libm */
{
    double q;
    if (m <= 0.0) return 0.0;
    q = (double)(long long)(x / m);
    x -= q * m;
    while (x < 0.0) x += m;
    while (x >= m) x -= m;
    return x;
}
static float pv(const Trio* t, int i) { return t->ctl[i] ? *t->ctl[i] : 0.0f; }

static int put_uint(char* d, int cap, unsigned v)
{
    char tmp[12]; int n = 0, i;
    if (v == 0) tmp[n++] = '0';
    while (v > 0 && n < 11) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    if (n > cap) n = cap;
    for (i = 0; i < n; i++) d[i] = tmp[n - 1 - i];
    return n;
}

static void put_str(char* d, int* n, const char* s, int cap)
{
    while (*s && *n < cap) d[(*n)++] = *s++;
}

/* ---------------- MIDI ---------------- */
static void midi_send(Trio* t, int chord, uint32_t frame,
                      uint8_t st, uint8_t d1, uint8_t d2)
{
    LV2_Atom_Forge* f = chord ? &t->forge_chord : &t->forge_perc;
    uint8_t msg[3];
    if (chord ? !t->seq_chord : !t->seq_perc) return;   /* port non branche */
    if (!t->map) return;
    msg[0] = st; msg[1] = d1; msg[2] = d2;
    lv2_atom_forge_frame_time(f, (int64_t)frame);
    lv2_atom_forge_atom(f, 3, t->urid_midi);
    lv2_atom_forge_raw(f, msg, 3);
    lv2_atom_forge_pad(f, 3);
}

static void chords_all_off(Trio* t, uint32_t frame)
{
    int i;
    for (i = 0; i < CHORD_VOICES; i++) {
        if (t->chord_note[i]) {
            midi_send(t, 1, frame, 0x80, t->chord_note[i], 0);
            t->chord_note[i] = 0;
            t->chord_off[i] = -1;
        }
    }
}

/* ---------------- son ---------------- */
static void voice_start(Trio* t, int snd)
{
    int i, slot = 0;
    uint64_t oldest = (uint64_t)-1;
    int base = snd_port_base(snd);
    float vol   = clampf(t->inst_vol[snd], 0.0f, 1.0f);
    float pitch = clampf(pv(t, base + 1), 0.5f, 2.0f);
    float decay = clampf(pv(t, base + 2), 0.0f, 1.0f);
    float tone  = clampf(pv(t, base + 3), 0.0f, 1.0f);
    Voice* v;

    for (i = 0; i < NUM_VOICES; i++) {
        if (!t->voices[i].active) { slot = i; break; }
        if (t->voices[i].age < oldest) { oldest = t->voices[i].age; slot = i; }
    }
    v = &t->voices[slot];
    {
        const PercSample* ps = snd_of(snd);
        if (SND_RR[snd] && (t->rr[snd] ^= 1)) ps = SND_RR[snd];   /* aller, retour, aller... */
        v->pcm = ps->data;
        v->len = (int)ps->len;
    }
    v->phase = 0.0;
    v->inc = (double)pitch * ((double)PERC_DATA_RATE / t->sr);
    v->gain = vol;
    v->env = 1.0f;
    v->tone_z = 0.0f;
    v->tone_a = 0.06f + 0.94f * tone;
    {
        float tau = 0.06f + 1.4f * decay;
        float k = 1.0f - (float)(1.0 / (tau * t->sr));
        v->decay_k = clampf(k, 0.90f, 0.99995f);
    }
    v->active = 1;
    v->age = ++t->age;
}

/* Port MUET : 0 = l'instrument joue, 1 = il est coupe. L'inverse serait
   piege - un port non branche ou absent de la pedalboard vaut 0, et tout
   se taisait (bug du BUILD2/3). */
static int is_on(const Trio* t, int i) { return !t->inst_mute[i]; }

/* le switch ne fait tourner que les instruments gardes */
static int next_active(const Trio* t, int from)
{
    int i, n = from;
    for (i = 0; i < NSND; i++) {
        n = (n + 1) % NSND;
        if (is_on(t, n)) return n;
    }
    return from;
}

static void style_to_grid(Trio* t);
static void flash(Trio* t, const char* m);

/* L'accord courant : la suite du style, transposee par la tonalite. */
static void chord_of_bar(const Trio* t, int bar, uint8_t* out, int* n)
{
    int key = (int)clampf(pv(t, P_KEY), 0.0f, (float)(NKEYS - 1));
    int sty = (int)clampf(pv(t, P_ACC_STYLE), 0.0f, (float)(NACC - 1));
    int hold = (int)clampf(pv(t, P_ACC_HOLD), 1.0f, 4.0f);
    int color = (int)clampf(pv(t, P_ACC_COLOR), 0.0f, 3.0f);
    int minor_key = key >= 12;
    int tonic = key % 12;
    const Grid* g = &GRIDS[sty];
    /* La grille d'accords a SA longueur, independante de celle du motif. */
    int idx = (bar / (hold < 1 ? 1 : hold)) % g->len;
    Chord c = minor_key ? g->min[idx] : g->maj[idx];
    int root = (tonic + c.root) % 12;
    int iv[5], cnt = 0, i;

    iv[cnt++] = 0;                                   /* fondamentale */
    if (color == 3) iv[cnt++] = 5;                   /* sus4 */
    else if (c.q == Q_MIN || c.q == Q_DIM) iv[cnt++] = 3;
    else iv[cnt++] = 4;
    iv[cnt++] = (c.q == Q_DIM) ? 6 : 7;              /* quinte, diminuee si besoin */
    if (color >= 1) {                                /* septieme selon la fonction */
        if (c.q == Q_MAJ) iv[cnt++] = 11;
        else if (c.q == Q_DIM) iv[cnt++] = 9;        /* septieme diminuee */
        else iv[cnt++] = 10;
    }
    if (color == 2) iv[cnt++] = 14;                  /* neuvieme */

    /* Liage des voix : chaque note prend l'octave la plus proche de l'accord
       precedent, sinon la main saute d'un bout du clavier a l'autre. */
    for (i = 0; i < cnt; i++) {
        int p = 48 + ((root + iv[i]) % 12) + ((iv[i] >= 12) ? 12 : 0);
        while (p < t->voice_center - 6) p += 12;
        while (p > t->voice_center + 6) p -= 12;
        if (p < 36) p += 12;
        if (p > 84) p -= 12;
        out[i] = (uint8_t)p;
    }
    *n = cnt;
}

/* Reecrire un port d'entree via l'hote (kx). Le changement qui revient est
   reconnu grace a kx_pending et n'est pas pris pour une main sur le bouton. */
static void kx_write(Trio* t, int port, float v)
{
    if (!t->kx) return;
    t->kx_pending_port = port;
    t->kx_pending_val = v;
    t->kx_pending_t = 0.3;
    t->kx->request_change(t->kx->handle, (uint32_t)port, v);
}

/* Le mode dont la BOUCLE joue. En PERCU on garde celle qu'on avait :
   on frappe par-dessus le sequenceur ou le rythme qui tourne. */
static int lm(const Trio* t)
{
    return t->mode == M_PERCU ? t->loop_mode : t->mode;
}

/* Le motif source : la grille du sequenceur, ou celle du favori joue. */
typedef uint8_t PatRow[MAX_STEPS];
static const PatRow* src_pat(const Trio* t)
{
    if (lm(t) == M_FAV && t->fav_cur >= 0 && t->fav_cur < NFAV) return (const PatRow*)t->fav[t->fav_cur].pat;
    return (const PatRow*)t->pattern;
}

/* ---------------- grille ---------------- */
/* La signature commande tout : un temps vaut 16/denominateur pas internes,
   une mesure en vaut numerateur fois plus. Les STYLES restent en 4/4. */
static int fav_ok(const Trio* t) { return t->fav_cur >= 0 && t->fav_cur < NFAV && t->fav[t->fav_cur].used; }

static int spb_of(const Trio* t)
{
    int den = (int)(pv(t, P_SIG_DEN) + 0.5f);
    if (lm(t) == M_RYTHME) return 4;
    if (lm(t) == M_FAV) return (fav_ok(t) && t->fav[t->fav_cur].den >= 8) ? 2 : 4;
    if (den <= 4) return 4;
    if (den >= 8) return 2;
    return 4;
}

static int spbar_of(const Trio* t)
{
    int num = (int)(pv(t, P_SIG_NUM) + 0.5f);
    if (lm(t) == M_RYTHME) return STEPS_PER_BAR;
    if (lm(t) == M_FAV) num = fav_ok(t) ? t->fav[t->fav_cur].num : 4;
    if (num < 2) num = 4;
    if (num > 12) num = 12;
    { int v = num * spb_of(t); return v > MAX_SPBAR ? MAX_SPBAR : v; }
}

static int bars_of(const Trio* t)
{
    int b = (int)(pv(t, P_BARS) + 0.5f);
    if (lm(t) == M_FAV) b = fav_ok(t) ? t->fav[t->fav_cur].bars : 1;
    if (b < 1) b = 1;
    if (b > MAX_BARS) b = MAX_BARS;
    if (b == 3) b = 2;
    if (b > 4 && b < 8) b = 4;
    return b;
}

/* Changer de mode. La copie RYTHMES -> SEQUENCEUR part de la boucle qui
   jouait (meme si on est passe par PERCU entre-temps), et se fait avec la
   geometrie du SEQUENCEUR : avant BUILD26 elle prenait encore celle des
   rythmes (4/4 sur 16 pas) quand on changeait de mode a l'arret. */
static void geom(Trio* t)
{
    t->spb = spb_of(t);
    t->spbar = spbar_of(t);
    t->total_steps = bars_of(t) * t->spbar;
    if (t->total_steps > MAX_STEPS) t->total_steps = MAX_STEPS;
    while (t->step_pos >= (double)t->total_steps) t->step_pos -= (double)t->total_steps;
    if (t->cur_step >= t->total_steps) t->cur_step = -1;
}

static int fav_first(const Trio* t, int from)       /* case pleine suivante, from exclu */
{
    int i;
    for (i = 1; i <= NFAV; i++) { int k = (from + i + NFAV) % NFAV; if (t->fav[k].used) return k; }
    return -1;
}

/* Un favori revient dans le SEQUENCEUR pour etre retouche : sa grille, et
   sa signature reecrite sur les ports pour que l'encodeur et le web suivent. */
static void fav_to_grid(Trio* t)
{
    int f = t->fav_cur;
    if (f < 0 || f >= NFAV || !t->fav[f].used) return;
    memcpy(t->pattern, t->fav[f].pat, sizeof(t->pattern));
    memset(t->skip_once, 0, sizeof(t->skip_once));
    if (t->kx) {
        t->kx->request_change(t->kx->handle, P_SIG_NUM, (float)t->fav[f].num);
        t->kx->request_change(t->kx->handle, P_SIG_DEN, (float)t->fav[f].den);
        t->kx->request_change(t->kx->handle, P_BARS, (float)t->fav[f].bars);
    }
    t->tempo_set = 1; t->learn = 2;
    flash(t, "COPIED");
}

static void apply_mode(Trio* t, int m)
{
    int from = lm(t);
    t->mode = m; t->pend_mode = -1;
    t->sub = SUB_MAIN; t->led_dirty = 1;
    t->save_arm_t = 0.0;
    if (m != M_PERCU) t->loop_mode = m;
    if (m == M_FAV) {               /* on part de la case de l'encodeur si elle est pleine */
        int k = t->fav[t->fav_sel].used ? t->fav_sel
              : (t->fav_cur >= 0 && t->fav[t->fav_cur].used) ? t->fav_cur : fav_first(t, t->fav_sel);
        if (k >= 0) t->fav_cur = k;
        else { t->running = 0; flash(t, "NONE"); }
    }
    geom(t);
    if (from == M_RYTHME && m == M_SEQ) style_to_grid(t);
    if (from == M_FAV && m == M_SEQ) fav_to_grid(t);
}

static void update_timing(Trio* t)
{
    float bpm;
    if (!t->ports_seen) {
        int k;
        for (k = 0; k < NSND; k++) {
            t->mute_prev[k] = pv(t, mute_port(k));
            t->vol_prev[k]  = pv(t, snd_port_base(k));
            t->inst_mute[k] = t->mute_prev[k] > 0.5f;
            t->inst_vol[k]  = clampf(t->vol_prev[k], 0.0f, 1.0f);
        }
        t->sel_inst_prev = pv(t, P_SEL_INST);
        t->sel_on_prev = pv(t, P_SEL_ON);
        t->sel_vol_prev = pv(t, P_SEL_VOL);
        t->sel_cur = (int)clampf(t->sel_inst_prev, 0.0f, (float)(NSND - 1));
        t->tempo_port_prev = pv(t, P_TEMPO);
        t->tempo = clampf(t->tempo_port_prev < 20.0f ? 100.0f : t->tempo_port_prev, 40.0f, 200.0f);
        t->mode_port_prev = pv(t, P_MODE);
        t->sndl_prev = pv(t, P_SND_L);
        t->sndr_prev = pv(t, P_SND_R);
        t->style_prev = pv(t, P_STYLE);
        t->mode = (int)clampf(t->mode_port_prev, 0.0f, 3.0f);
        t->loop_mode = t->mode == M_PERCU ? M_SEQ : t->mode;
        t->inst_l = (int)clampf(t->sndl_prev, 0.0f, NSND - 1);
        t->inst_r = (int)clampf(t->sndr_prev, 0.0f, NSND - 1);
        t->style = (int)clampf(t->style_prev, 0.0f, NSTYLES - 1);
        t->style_a = t->style;
        t->style_b = (t->style + 1) % NSTYLES;
        t->fav_prev = pv(t, P_FAV_SLOT);
        t->fav_sel = (int)clampf(t->fav_prev - 1.0f, 0.0f, NFAV - 1);
        t->fav_cur = t->fav_sel;
        t->ports_seen = 1;
    } else {
        /* un port ne reprend la main QUE s'il bouge : sinon il annule sans
           cesse ce qu'on vient de faire au pied */
        float x = pv(t, P_TEMPO);
        if (x != t->tempo_port_prev) {
            t->tempo_port_prev = x;
            t->tempo = clampf(x, 40.0f, 200.0f);
            t->tempo_set = 1;
            t->tempo_show = 1.5;        /* on doit VOIR ce qu'on regle */
        }
        x = pv(t, P_MODE);
        if (x != t->mode_port_prev) {
            t->mode_port_prev = x;
            t->pend_mode = (int)clampf(x, 0.0f, 3.0f);
            if (!t->running) {                 /* rien ne tourne : tout de suite */
                apply_mode(t, t->pend_mode);
            }
        }
        x = pv(t, P_SND_L);
        if (x != t->sndl_prev) { t->sndl_prev = x; t->inst_l = (int)clampf(x, 0.0f, NSND - 1); }
        x = pv(t, P_SND_R);
        if (x != t->sndr_prev) { t->sndr_prev = x; t->inst_r = (int)clampf(x, 0.0f, NSND - 1); }
        x = pv(t, P_FAV_SLOT);
        if (x != t->fav_prev) {               /* l'encodeur FAVORI choisit la case */
            t->fav_prev = x;
            t->fav_sel = (int)clampf(x - 1.0f, 0.0f, NFAV - 1);
            t->save_arm_t = 0.0;              /* changer de case annule une confirmation */
            if (lm(t) == M_FAV && t->fav[t->fav_sel].used && t->sub == SUB_MAIN) {
                t->fav_cur = t->fav_sel;      /* en FAVORIS on l'entend tout de suite */
                geom(t);
            }
            t->led_dirty = 1;
        }
        x = pv(t, P_STYLE);
        if (x != t->style_prev) { t->style_prev = x; t->style = (int)clampf(x, 0.0f, NSTYLES - 1); }

        {   /* les interrupteurs et volumes par son, depuis l'interface web */
            int k;
            for (k = 0; k < NSND; k++) {
                float m = pv(t, mute_port(k));
                float g = pv(t, snd_port_base(k));
                if (m != t->mute_prev[k]) {
                    t->mute_prev[k] = m;
                    if (!(t->kx_pending_port == mute_port(k) && m == t->kx_pending_val))
                        t->inst_mute[k] = m > 0.5f;    /* venu du web */
                }
                if (g != t->vol_prev[k]) {
                    t->vol_prev[k] = g;
                    if (!(t->kx_pending_port == snd_port_base(k) && g == t->kx_pending_val))
                        t->inst_vol[k] = clampf(g, 0.0f, 1.0f);
                }
            }

        }
        {   /* les trois encodeurs de selection, depuis la machine */
            float si = pv(t, P_SEL_INST), so = pv(t, P_SEL_ON), sv = pv(t, P_SEL_VOL);
            if (si != t->sel_inst_prev) {
                t->sel_inst_prev = si;
                t->sel_cur = (int)clampf(si, 0.0f, (float)(NSND - 1));
                t->sel_show = 2.0;
            }
            if (so != t->sel_on_prev) {
                /* TOUT changement bascule l'instrument choisi. Prendre la
                   valeur du port ne marcherait pas : apres avoir coupe un
                   son, le port reste a zero et le suivant ne bougerait plus. */
                t->sel_on_prev = so;
                t->inst_mute[t->sel_cur] = !t->inst_mute[t->sel_cur];
                t->mute_prev[t->sel_cur] = t->inst_mute[t->sel_cur] ? 1.0f : 0.0f;
                kx_write(t, mute_port(t->sel_cur), t->mute_prev[t->sel_cur]);
                t->sel_show = 2.0;
            }
            if (sv != t->sel_vol_prev) {
                /* AU CRAN (recette EQ10) : le plus petit saut jamais vu est un
                   cran ; un gros ecart est le bouton bouge ailleurs, pas un
                   geste ; deux crans rapproches valent x5 ; 4 crans par bloc. */
                float d = sv - t->sel_vol_prev, ad = d < 0 ? -d : d;
                int steps, sign = d < 0 ? -1 : 1;
                t->sel_vol_prev = sv;
                if (ad > 0.30f) steps = 0;
                else {
                    if (ad < t->notch && ad > 0.0015f) t->notch = ad;
                    steps = (int)(ad / t->notch + 0.5f);
                    if (steps < 1) steps = 1;
                    if (steps > 4) steps = 4;
                    if (t->now_s - t->last_detent_s < 0.07) steps *= 5;
                    t->last_detent_s = t->now_s;
                }
                if (steps) {
                    float v = clampf(t->inst_vol[t->sel_cur] + 0.05f * (float)(sign * steps), 0.0f, 1.0f);
                    t->inst_vol[t->sel_cur] = v;
                    t->vol_prev[t->sel_cur] = v;
                    kx_write(t, snd_port_base(t->sel_cur), v);   /* le web suit */
                    t->sel_show = 2.0;
                }
            }
        }
    }

    bpm = clampf(t->tempo, 40.0f, 200.0f);
    t->spb = spb_of(t);
    t->spbar = spbar_of(t);
    t->spstep = t->sr * 60.0 / ((double)bpm * (double)t->spb);
    t->total_steps = bars_of(t) * t->spbar;
    if (t->total_steps > MAX_STEPS) t->total_steps = MAX_STEPS;
    while (t->step_pos >= (double)t->total_steps) t->step_pos -= (double)t->total_steps;
    if (t->cur_step >= t->total_steps) t->cur_step = 0;
}

static int nearest_step(const Trio* t)
{
    int st = (int)((t->step_pos / 2.0) + 0.5) * 2;   /* arrondi a la croche */
    while (st >= t->total_steps) st -= t->total_steps;
    while (st < 0) st += t->total_steps;
    return st;
}

static void flash(Trio* t, const char* m) { t->msg = m; t->msg_t = 0.7; }

static void do_tap(Trio* t)
{
    double dt;
    if (t->sync_src) return;                  /* BUILD35 : le tempo vient du looper */
    dt = t->now_s - t->tap_last;
    t->tap_last = t->now_s;
    if (dt < 0.25 || dt > 2.0) {              /* trop lent : le compte repart de 1 */
        t->tap_n = 0;
        t->tap_count = 1;
        return;
    }
    t->tap_count++;
    if (t->tap_n < 3) { t->tap_iv[t->tap_n] = dt; t->tap_n++; }
    else { t->tap_iv[0] = t->tap_iv[1]; t->tap_iv[1] = t->tap_iv[2]; t->tap_iv[2] = dt; }
    {
        int i; double s = 0.0;
        for (i = 0; i < t->tap_n; i++) s += t->tap_iv[i];
        if (s > 0.0) t->tempo = clampf((float)(60.0 / (s / t->tap_n)), 40.0f, 200.0f);
    }
    t->tempo_set = 1;
}

/* Le son des frappes de tempo est celui du metronome, jamais l'instrument
   courant : on compte, on ne joue pas. */
static void tap_click(Trio* t)
{
    voice_start(t, (t->tap_count % 4) == 1 ? METRO_STRONG : METRO_WEAK);
}

static void start_from_zero(Trio* t)
{
    t->acc_bar = 0;
    t->bar_seen = 0;
    t->last_bar_step = -1;
    t->running = 1;
    if (t->sync_src) {
        /* BUILD35 : sous horloge, la tete de lecture appartient au looper.
           On part LA OU IL EN EST ; tout juste a un debut de pas, ce pas
           sonne, sinon on attend le suivant (pas de coup en retard). */
        double fr = t->step_pos - (double)(int)t->step_pos;
        t->cur_step = fr < 0.3 ? -1 : (int)t->step_pos;
        t->led_rearm = 1;
        return;
    }
    t->step_pos = 0.0;
    /* -1 et non 0 : sinon le pas 0 - le temps fort, la ou est le kick -
       n'est jamais joue au redemarrage, puisque on_step() ne part que quand
       le pas CHANGE. C'etait le silence entendu apres un play. */
    t->cur_step = -1;
    t->led_rearm = 1;
}

/* passer des rythmes au sequenceur recopie le motif : on le modifie au lieu
   de l'ecrire. */
/* Les STYLES sont ecrits en 4/4 sur 16 pas. La grille du sequenceur, elle,
   suit la signature : une mesure a 3/4 ne fait que 12 pas, une a 6/8 que 12
   aussi mais avec des temps de croche. On recopie donc TEMPS PAR TEMPS, pas
   pas par pas - sinon tout se decale des qu'on quitte le 4/4. */
static void style_to_grid(Trio* t)
{
    int m, beat, sub, i, bars;
    update_timing(t);                       /* la signature d'abord */
    memset(t->pattern, 0, sizeof(t->pattern));
    bars = t->spbar ? t->total_steps / t->spbar : 1;
    if (bars < 1) bars = 1;
    for (m = 0; m < bars; m++) {
        for (beat = 0; beat < t->spbar / t->spb; beat++) {
            for (sub = 0; sub < t->spb; sub++) {
                /* position equivalente dans la mesure du style : le style a
                   quatre temps de quatre pas ; on plie au-dela. */
                int sbeat = beat % 4;
                int ssub  = (t->spb == 4) ? sub : (sub * 4) / t->spb;
                uint16_t k = STYLES[t->style].pat[sbeat * 4 + (ssub & 3)];
                int dst = m * t->spbar + beat * t->spb + sub;
                if (dst >= t->total_steps) break;
                for (i = 0; i < NSND; i++)
                    if (k & (uint16_t)(1u << i)) t->pattern[i][dst] = 1;
            }
        }
    }
    flash(t, "COPIED");
}

static void clear_all(Trio* t)
{
    memset(t->pattern, 0, sizeof(t->pattern));
    memset(t->skip_once, 0, sizeof(t->skip_once));
    memset(t->undo_has, 0, sizeof(t->undo_has));
    t->tap_count = 0;
    t->arm_at = 0.0;
    t->learn = 0;
    t->running = 0;
    t->sub = SUB_MAIN;
    t->tempo_set = 0;
    t->tap_n = 0;
    t->step_pos = 0.0;
    t->cur_step = 0;
    flash(t, "CLEAR");
    t->led_dirty = 1;
}

/* ---------------- gestes ---------------- */
/* RYTHMES et FAVORIS partagent les memes gestes : on y parcourt des
   « elements », des styles dans l'un, des cases de favori dans l'autre. */
static int is_player(const Trio* t) { return t->mode == M_RYTHME || t->mode == M_FAV; }
static int item_cur(const Trio* t) { return t->mode == M_FAV ? t->fav_cur : t->style; }
static int item_next(const Trio* t, int from)
{
    if (t->mode == M_FAV) { int k = fav_first(t, from); return k < 0 ? from : k; }
    return (from + 1) % NSTYLES;
}
static int item_ok(const Trio* t, int i)
{
    if (t->mode == M_FAV) return i >= 0 && i < NFAV && t->fav[i].used;
    return i >= 0 && i < NSTYLES;
}
static void item_set(Trio* t, int i)
{
    if (!item_ok(t, i)) return;
    if (t->mode == M_FAV) {
        t->fav_cur = i; t->fav_sel = i;
        t->fav_prev = (float)(i + 1);             /* l'echo kx ne sera pas pris pour la main */
        geom(t);
        kx_write(t, P_FAV_SLOT, (float)(i + 1));  /* l'encodeur et le web suivent */
    } else t->style = i;
}
static int* pair_a(Trio* t) { return t->mode == M_FAV ? &t->fav_a : &t->style_a; }
static int* pair_b(Trio* t) { return t->mode == M_FAV ? &t->fav_b : &t->style_b; }
/* nom court (7 signes au plus) d'un element */
static void item_name(const Trio* t, int i, char* b)
{
    int n = 0;
    if (t->mode == M_FAV) {
        put_str(b, &n, "FAV ", 7);
        b[n++] = (char)('1' + (i < 0 ? 0 : i % NFAV));
    } else put_str(b, &n, STYLES[i < 0 ? 0 : i % NSTYLES].name, 7);
    b[n] = 0;
}
static int player_can_start(Trio* t)
{
    if (t->mode != M_FAV) return 1;
    if (item_ok(t, t->fav_cur)) return 1;
    { int k = fav_first(t, t->fav_cur); if (k >= 0) { item_set(t, k); return 1; } }
    flash(t, "NONE");
    return 0;
}
static void press_left(Trio* t)
{
    if (t->mode == M_PERCU) {
        if (t->sub == SUB_SELECT) return;          /* choosing : each foot steps its sound at release */
        voice_start(t, t->inst_l);
        return;
    }

    if (t->mode == M_SEQ) {
        if (t->sub == SUB_TRANSPORT) return;       /* traite au relache */
        voice_start(t, t->inst_l);                 /* le son part toujours a l'appui */

        if (!t->running && t->sync_src) {
            /* BUILD35 : sous horloge, la frappe lance la boucle LA OU EN EST
               le looper, et se pose au pas le plus proche. */
            int st;
            if (t->learn == 0) {
                memset(t->pattern, 0, sizeof(t->pattern));
                memset(t->skip_once, 0, sizeof(t->skip_once));
                t->learn = 2;
            }
            start_from_zero(t);
            st = nearest_step(t);
            t->pattern[t->inst_l][st] = 1;
            if ((double)st >= t->step_pos) t->skip_once[t->inst_l][st] = 1;
            t->posed_at = st; t->posed_t = 1.0;
            flash(t, "GO");
            return;
        }
        if (!t->running) {
            /* Si le tempo est deja connu (tape a droite ou regle a l'encodeur),
               la premiere frappe est le temps 1 et la boucle part aussitot. */
            if (t->tempo_set && t->learn == 0) {
                memset(t->pattern, 0, sizeof(t->pattern));
                memset(t->skip_once, 0, sizeof(t->skip_once));
                update_timing(t);
                start_from_zero(t);
                t->learn = 2;
                t->pattern[t->inst_l][0] = 1;
                t->skip_once[t->inst_l][0] = 1;   /* elle vient de sonner sous le pied */
                t->posed_at = 0; t->posed_t = 1.0;
                flash(t, "GO");
                return;
            }
            /* Sinon les deux premieres frappes DONNENT le tempo et sont
               enregistrees : la premiere est le temps 1, la seconde le 2. */
            if (t->learn == 0) {
                t->learn = 1;
                t->learn_t0 = t->now_s;
                memset(t->pattern, 0, sizeof(t->pattern));
                t->pattern[t->inst_l][0] = 1;
                t->posed_at = 0; t->posed_t = 1.0;
                return;
            } else {
                double d = t->now_s - t->learn_t0;
                if (d < 0.25 || d > 3.0) {         /* trop loin : on repart */
                    t->learn_t0 = t->now_s;
                    memset(t->pattern, 0, sizeof(t->pattern));
                    t->pattern[t->inst_l][0] = 1;
                    t->posed_at = 0; t->posed_t = 1.0;
                    return;
                }
                t->tempo = clampf((float)(60.0 / d), 40.0f, 200.0f);
                t->tempo_set = 1;
                t->learn = 2;
                update_timing(t);
                t->running = 1;
                t->step_pos = (double)t->spb;      /* on est pile au temps 2 */
                t->cur_step = t->spb;
                t->pattern[t->inst_l][t->spb] = 1;
                t->posed_at = t->spb; t->posed_t = 1.0;
                t->led_rearm = 1;
                flash(t, "GO");
                return;
            }
        }
        if (t->running && t->countin == 0) {
            int st = nearest_step(t);
            t->pattern[t->inst_l][st] = 1;
            /* Le son vient de partir sous le pied. Si le pas quantifie est
               encore DEVANT la tete de lecture, elle y arriverait quelques
               dizaines de millisecondes plus tard et on entendrait deux coups.
               On le marque donc comme deja sonne, pour ce tour seulement. */
            if ((double)st >= t->step_pos) t->skip_once[t->inst_l][st] = 1;
            /* Le coup reste PROVISOIRE tant que le pied n'est pas releve :
               sinon la frappe qui ouvre un appui long annulerait le refaire. */
            t->prov_inst = t->inst_l;
            t->prov_step = st;
            t->posed_at = st;                      /* on montre OU on vient de poser */
            t->posed_t = 1.2;
        }
        return;
    }
    /* M_RYTHME, choix de la paire : le gauche balaie les styles, et l'on
       entend tout de suite le style propose si la boucle tourne */
    if (t->sub == SUB_SELECT) {
        t->sel_val = item_next(t, t->sel_val);
        item_set(t, t->sel_val);
        t->led_dirty = 1;
        return;
    }
    /* en paire : le gauche joue A (et lance s'il le faut) */
    if (t->sub == SUB_PAIRE) {
        item_set(t, *pair_a(t));
        if (!t->running) start_from_zero(t);
        flash(t, "A");
        t->led_dirty = 1;
        return;
    }
    /* RYTHMES / FAVORIS : lance ou arrete, meme si le tempo n'a jamais ete tape */
    if (t->running) { t->running = 0; flash(t, "STOP"); }
    else if (player_can_start(t)) { start_from_zero(t); flash(t, "PLAY"); }
    t->led_dirty = 1;
}

/* Appui long a gauche :
   - en TRANSPORT et a l'arret : efface tout
   - en edition : annule la piste de l'instrument courant, et un second appui
     long la remet. Reposer un coup sur cet instrument abandonne le retour. */
static void pair_lock(Trio* t)
{
    t->sub = SUB_PAIRE;
    t->lock = 1; t->lock_l = t->inst_l; t->lock_r = t->inst_r;
    flash(t, "LOCKED");
}
static void long_left(Trio* t)
{
    if (t->mode == M_PERCU) {
        if (t->sub == SUB_SELECT) pair_lock(t);
        else if (t->sub == SUB_PAIRE) { t->sub = SUB_MAIN; flash(t, "SOLO"); }
        t->led_dirty = 1;
        return;
    }
    if (t->mode != M_SEQ) return;
    if (t->sub == SUB_TRANSPORT) {
        /* la tenue efface tout si l'appui est parti de l'ARRET - le play
           lance a l'appui est alors annule par l'effacement */
        if (t->left_from_stop) clear_all(t);
        return;
    }
    {
        int i = t->inst_l;
        if (t->prov_inst >= 0) {                    /* on retire le coup d'ouverture */
            t->pattern[t->prov_inst][t->prov_step] = 0;
            t->prov_inst = -1;
            t->posed_t = 0.0;
        }
        if (t->undo_has[i]) {                       /* refaire */
            memcpy(t->pattern[i], t->undo_buf[i], sizeof(t->pattern[i]));
            t->undo_has[i] = 0;
            flash(t, "REDONE");
        } else {                                    /* annuler */
            memcpy(t->undo_buf[i], t->pattern[i], sizeof(t->pattern[i]));
            memset(t->pattern[i], 0, sizeof(t->pattern[i]));
            memset(t->skip_once[i], 0, sizeof(t->skip_once[i]));
            t->undo_has[i] = 1;
            flash(t, "UNDONE");
        }
        t->led_dirty = 1;
    }
}

/* le droit FRAPPE (donc agit a l'appui) partout sauf en transport */
static int in_transport(const Trio* t)
{
    return t->mode == M_SEQ && t->sub == SUB_TRANSPORT;
}
/* un switch qui ne frappe pas peut attendre le relache */
static int right_sounds(const Trio* t)
{
    if (is_player(t)) {
        /* RYTHMES / FAVORIS : le droit ne frappe que pour TAPER le tempo a l'arret ou
           pour appeler le style B en paire. Changer de style ou valider attend
           le relache - sinon l'appui long qui ouvre la paire changerait
           d'abord de style. */
        if (t->sub == SUB_PAIRE) return 1;
        if (t->sub == SUB_SELECT) return 0;
        return !t->running;
    }
    return !in_transport(t) && !(t->mode == M_PERCU && t->sub == SUB_SELECT);
}

static void press_right(Trio* t)
{
    if (t->mode == M_PERCU) {
        if (t->sub == SUB_SELECT) return;          /* on valide au relache */
        if (t->sub == SUB_PAIRE) { voice_start(t, t->inst_r); return; }
        t->inst_l = next_active(t, t->inst_l);        /* on entend le nouveau son */
        voice_start(t, t->inst_l);
        t->led_dirty = 1;
        return;
    }
    if (t->mode == M_SEQ) {
        if (!t->running && t->sync_src) {         /* BUILD35 : pas de tempo a taper */
            start_from_zero(t); t->learn = 2; flash(t, "SYNC");
            return;
        }
        if (!t->running) {                        /* au depart, il donne le tempo */
            do_tap(t);
            tap_click(t);
            return;
        }
        t->inst_l = next_active(t, t->inst_l);    /* en jeu, il change d'instrument */
        voice_start(t, t->inst_l);
        t->led_dirty = 1;
        return;
    }
    /* en paire : le droit joue B */
    if (t->sub == SUB_PAIRE) {
        item_set(t, *pair_b(t));
        if (!t->running) start_from_zero(t);
        flash(t, "B");
        t->led_dirty = 1;
        return;
    }
    /* RYTHMES / FAVORIS : le tap donne le tempo et lance la boucle aussitot */
    if (!t->running && t->sync_src) {             /* BUILD35 : sous horloge, il lance */
        if (player_can_start(t)) { start_from_zero(t); flash(t, "SYNC"); }
        return;
    }
    if (!t->running) {
        do_tap(t);
        tap_click(t);
        if (t->tempo_set && t->tap_n >= 1 && player_can_start(t)) start_from_zero(t);
        return;
    }
}

/* relache court a gauche : le coup pose devient definitif */
/* the next sound that is on, stepping over the one the other foot holds */
static int next_but(const Trio* t, int from, int other)
{
    int n = next_active(t, from);
    return n == other ? next_active(t, other) : n;
}
static void release_left_short(Trio* t)
{
    if (t->mode == M_PERCU && t->sub == SUB_SELECT) {
        t->inst_l = next_but(t, t->inst_l, t->inst_r);
        voice_start(t, t->inst_l);
        t->led_dirty = 1;
        return;
    }
    if (t->prov_inst >= 0) {
        t->undo_has[t->prov_inst] = 0;              /* on reedite : plus de refaire */
        t->prov_inst = -1;
    }
}

/* En transport, stop et play agissent A L'APPUI : attendre le relache
   mettait un temps de pied entre le geste et le son. */
static void press_left_transport(Trio* t)
{
    t->left_from_stop = !t->running;
    if (t->running) { t->running = 0; flash(t, "STOP"); }
    else { start_from_zero(t); t->countin = 0; flash(t, "PLAY"); }
    t->led_dirty = 1;
}

static void release_right_short(Trio* t)
{
    if (is_player(t)) {
        if (t->sub == SUB_SELECT) {
            if (t->sel_stage == 0) {               /* premier element valide */
                *pair_a(t) = t->sel_val;
                t->sel_stage = 1;
                /* le second part sur l'ancien B, ou sur le suivant s'il tombait sur A */
                t->sel_val = (item_ok(t, *pair_b(t)) && *pair_b(t) != t->sel_val) ? *pair_b(t)
                                                                                 : item_next(t, t->sel_val);
                item_set(t, t->sel_val);
                flash(t, t->mode == M_FAV ? "FAV B" : "STYLE 2");
            } else {                               /* second element valide */
                *pair_b(t) = t->sel_val;
                t->sub = SUB_PAIRE;
                item_set(t, *pair_a(t));           /* on repart sur le A */
                flash(t, "PAIR");
            }
        } else if (t->sub == SUB_MAIN && t->running) {   /* element suivant */
            item_set(t, item_next(t, item_cur(t)));
            flash(t, t->mode == M_FAV ? FAV_NAMES[t->fav_cur] : STYLES[t->style].name);
        }
        t->led_dirty = 1;
        return;
    }
    /* SEQUENCEUR en transport : le droit SAUVE dans la case de l'encodeur
       FAVORI. Premier appui = on demande, second dans les 3 s = on ecrit. */
    if (t->mode == M_SEQ && t->sub == SUB_TRANSPORT) {
        int f = t->fav_sel, i, k, any = 0;
        for (i = 0; i < NSND && !any; i++) for (k = 0; k < t->total_steps; k++) if (t->pattern[i][k]) { any = 1; break; }
        if (!any) { flash(t, "EMPTY"); t->save_arm_t = 0.0; return; }
        if (t->save_arm_t <= 0.0) {
            t->save_arm_t = 3.0;
            flash(t, t->fav[f].used ? WORD_REPLACE : WORD_SAVE);
        } else {
            t->save_arm_t = 0.0;
            memcpy(t->fav[f].pat, t->pattern, sizeof(t->fav[f].pat));
            t->fav[f].num = (uint8_t)(t->spbar / t->spb);
            t->fav[f].den = (uint8_t)(t->spb == 2 ? 8 : 4);
            t->fav[f].bars = (uint8_t)(t->total_steps / t->spbar);
            t->fav[f].tempo = t->tempo;
            t->fav[f].used = 1;
            flash(t, "SAVED");
        }
        t->led_dirty = 1;
        return;
    }
    /* En transport le droit ne fait RIEN au clic court : l'effacement d'une
       piste se fait par l'appui long a gauche en edition, pas ici. */
    if (t->mode == M_PERCU && t->sub == SUB_SELECT) {
        t->inst_r = next_but(t, t->inst_r, t->inst_l);
        voice_start(t, t->inst_r);
        t->led_dirty = 1;
        return;
    }
}

static void long_right(Trio* t)
{
    if (t->mode == M_PERCU) {
        if (t->sub == SUB_SELECT) pair_lock(t);    /* the pair chosen is kept */
        else if (t->sub == SUB_PAIRE) { t->sub = SUB_SELECT; flash(t, "CHOOSE"); }
        else {
            if (t->lock) { t->inst_l = t->lock_l; t->inst_r = t->lock_r; }
            if (t->inst_r == t->inst_l) t->inst_r = next_active(t, t->inst_l);
            t->sub = t->lock ? SUB_PAIRE : SUB_SELECT;
            flash(t, "PAIR");
        }
        t->led_dirty = 1;
        return;
    }
    if (t->mode == M_SEQ) {
        t->sub = (t->sub == SUB_TRANSPORT) ? SUB_MAIN : SUB_TRANSPORT;
        flash(t, t->sub == SUB_TRANSPORT ? "TRANSP" : "EDIT");
        t->led_dirty = 1;
        return;
    }
    /* M_RYTHME : la tenue longue ouvre le choix de la PAIRE de styles
       (gauche balaie, droite valide STYLE 1 puis STYLE 2) ; en paire ou en
       plein choix, elle ramene au mode initial. */
    if (is_player(t)) {
        if (t->sub == SUB_MAIN) {
            if (t->mode == M_FAV && fav_first(t, -1) < 0) { flash(t, "NONE"); return; }
            t->sub = SUB_SELECT;
            t->sel_stage = 0;
            t->style_before = item_cur(t);
            t->sel_val = item_ok(t, *pair_a(t)) ? *pair_a(t) : item_next(t, -1);
            item_set(t, t->sel_val);
            flash(t, t->mode == M_FAV ? "FAV A" : "STYLE 1");
        } else {
            if (t->sub == SUB_SELECT) item_set(t, t->style_before);   /* on renonce */
            t->sub = SUB_MAIN;
            flash(t, "STYLES");
        }
        t->led_dirty = 1;
    }
}

/* The right switch held three seconds : the next mode. The port follows, so
   the web page and the settings list show it ; if a loop runs the mode waits
   for the end of the cycle, as it does when the port is turned. */
static void mode_step(Trio* t)
{
    static const char* const NAMES[4] = { "PERCU", "SEQ", "RHYTHMS", "FAVS" };
    int m = ((t->pend_mode >= 0 ? t->pend_mode : t->mode) + 1) & 3;
    t->mode_port_prev = (float)m;
    kx_write(t, P_MODE, (float)m);
    t->pend_mode = m;
    if (!t->running) apply_mode(t, m);
    flash(t, NAMES[m]);
    t->led_dirty = 1;
}

/* ---------------- ecran ---------------- */
static int can_write(const Trio* t, int i, uint32_t cap)
{
    if (!t->hmi || !t->w[i].used || !t->w[i].addr) return 0;
    if (t->w[i].caps == 0u) return 1;      /* caps nulles = tout permis (mesure) */
    return (t->w[i].caps & cap) != 0u;
}

static void set_label(Trio* t, int i, const char* s)
{
    if (!can_write(t, i, LV2_HMI_AddressingCapability_Label)) return;
    if (strcmp(t->c_label[i], s) == 0) return;
    strncpy(t->c_label[i], s, 15); t->c_label[i][15] = 0;
    t->hmi->set_label(t->hmi->handle, t->w[i].addr, s);
}
static void set_value(Trio* t, int i, const char* s)
{
    if (!can_write(t, i, LV2_HMI_AddressingCapability_Value)) return;
    if (strcmp(t->c_value[i], s) == 0) return;
    strncpy(t->c_value[i], s, 15); t->c_value[i][15] = 0;
    t->hmi->set_value(t->hmi->handle, t->w[i].addr, s);
}
static void set_unit(Trio* t, int i, const char* s)
{
    if (!can_write(t, i, LV2_HMI_AddressingCapability_Unit)) return;
    if (strcmp(t->c_unit[i], s) == 0) return;
    strncpy(t->c_unit[i], s, 15); t->c_unit[i][15] = 0;
    t->hmi->set_unit(t->hmi->handle, t->w[i].addr, s);
}
static void set_ind_at(Trio* t, int port, float v)
{
    if (!can_write(t, port, LV2_HMI_AddressingCapability_Indicator)) return;
    t->hmi->set_indicator(t->hmi->handle, t->w[port].addr, clampf(v, 0.0f, 1.0f));
    if (port == P_TEMPO) t->ind_sent = 1;
}

/* ligne du son courant, et ligne de tous les autres melanges */
static int cols_of(const Trio* t)
{
    int c = t->spbar / 2;
    if (c < 2) c = 2;
    return c > DISP_COLS ? DISP_COLS : c;
}

/* Une mesure plus longue que 8 croches (12/4, 12/8...) se lit par FENETRES
   de 8 : la grille glisse avec la tete de lecture, qui reste donc visible. */
static int win_of(const Trio* t, int page)
{
    int in_bar = (t->cur_step < 0 ? 0 : t->cur_step) - page * t->spbar;
    if (t->spbar <= DISP_COLS * 2) return 0;
    return (in_bar / (DISP_COLS * 2)) * (DISP_COLS * 2);
}

static void render(const Trio* t, int page, char* top, char* bot)
{
    int c, ncol = cols_of(t);
    int base = page * t->spbar + win_of(t, page);
    for (c = 0; c < ncol; c++) {
        int a = base + c * 2, b = a + 1, ha = 0, hb = 0, s;
        if (a >= (page + 1) * t->spbar) { top[c] = ' '; bot[c] = ' '; continue; }
        if (lm(t) == M_RYTHME) {
            uint16_t m0 = STYLES[t->style].pat[(a % STEPS_PER_BAR)];
            uint16_t m1 = STYLES[t->style].pat[(b % STEPS_PER_BAR)];
            ha = ((m0 | m1) & (uint16_t)(1u << t->inst_l)) != 0;
            hb = ((m0 | m1) & ~(uint16_t)(1u << t->inst_l)) != 0;
        } else {
            const PatRow* P = src_pat(t);
            if (a < t->total_steps && P[t->inst_l][a]) ha = 1;
            if (b < t->total_steps && P[t->inst_l][b]) ha = 1;
            for (s = 0; s < NSND; s++) {
                if (s == t->inst_l) continue;
                if (a < t->total_steps && P[s][a]) hb = 1;
                if (b < t->total_steps && P[s][b]) hb = 1;
            }
        }
        {
            /* Le curseur ne doit JAMAIS disparaitre : X quand il passe sur un
               coup, I quand la case est vide. Sinon on perd la tete de lecture
               des qu'elle croise ce qu'on vient de poser. */
            int here = t->running && t->cur_step >= base && (t->cur_step - base) / 2 == c;
            top[c] = here ? (ha ? 'X' : 'I') : (ha ? 'O' : (c % 2 == 0 ? '.' : ' '));
            bot[c] = hb ? 'O' : (c % 2 == 0 ? '.' : ' ');   /* sans curseur */
        }
    }
    top[ncol] = 0;
    bot[ncol] = 0;
}

/* Ce que disent les deux switches. Un seul endroit pour le calculer : les
   libelles du firmware ET l'ecran dessine le lisent ici, donc ils ne
   peuvent pas se contredire. has_l / has_r a 0 : rien a changer. */
typedef struct { char ll[16], lv[16], rl[16], rv[16]; int has_l, has_r; } SwTexts;
static void sw_put(char* d, int* has, const char* s)
{
    int k = 0;
    while (s[k] && k < 15) { d[k] = s[k]; k++; }
    d[k] = 0;
    *has = 1;
}
#define SW_(dst, has, s) sw_put((dst), &(has), (s))
static void sw_texts(const Trio* t, SwTexts* o)
{
    char b[16];
    int n;
    unsigned bpm = (unsigned)(clampf(t->tempo, 40.0f, 200.0f) + 0.5f);
    int cs = t->cur_step < 0 ? 0 : t->cur_step;
    int page = cs / (t->spbar > 0 ? t->spbar : 16);
    memset(o, 0, sizeof(*o));
    if (t->mode == M_PERCU) {
        if (t->sub == SUB_SELECT) {
            SW_(o->ll, o->has_l, "NEXT");          /* each foot steps its own sound */
            SW_(o->rl, o->has_r, "NEXT");
        } else if (t->sub == SUB_PAIRE) {
            SW_(o->ll, o->has_l, snd_of(t->inst_l)->name);
            SW_(o->lv, o->has_l, "HIT");
            SW_(o->rl, o->has_r, snd_of(t->inst_r)->name);
            SW_(o->rv, o->has_r, "HIT");
        } else {
            SW_(o->ll, o->has_l, snd_of(t->inst_l)->name);
            SW_(o->lv, o->has_l, "HIT");
            SW_(o->rl, o->has_r, "SOUND");
            SW_(o->rv, o->has_r, "HOLD=PAIR");
        }
    } else if (t->mode == M_SEQ) {
        if (t->sub == SUB_TRANSPORT) {
            SW_(o->ll, o->has_l, t->running ? "STOP" : "PLAY");
            SW_(o->lv, o->has_l, t->running ? "" : "HOLD=CLR");
            /* le droit sauve dans la case de l'encodeur FAVORI ; la tenue
               ramene a l'edition */
            SW_(o->rl, o->has_r, t->save_arm_t > 0.0 ? "CONFIRM" : "SAVE");
            SW_(o->rv, o->has_r, FAV_NAMES[t->fav_sel]);
        } else if (!t->running) {
            {
                char bp[12] = {0};
                SW_(o->ll, o->has_l, snd_of(t->inst_l)->name);
                if (t->learn == 1) SW_(o->lv, o->has_l, "2ND HIT");
                else if (t->tempo_set) {
                    n = put_uint(bp, 3, bpm);
                    bp[n++]=' '; bp[n++]='B'; bp[n++]='P'; bp[n++]='M'; bp[n]=0;
                    SW_(o->lv, o->has_l, bp);
                } else SW_(o->lv, o->has_l, "1ST HIT");
            }
            {
                char bp[12] = {0};
                SW_(o->rl, o->has_r, t->sync_src ? "START" : "TAP");   /* au depart, il donne le tempo */
                if (t->sync_src) SW_(o->rv, o->has_r, "SYNC");
                else if (t->tempo_set) {
                    n = put_uint(bp, 3, bpm);
                    bp[n++]=' '; bp[n++]='B'; bp[n++]='P'; bp[n++]='M'; bp[n]=0;
                    SW_(o->rv, o->has_r, bp);
                } else SW_(o->rv, o->has_r, "2 CLICKS");
            }
        } else {
            char pos[8];
            int beat = (((t->cur_step < 0 ? 0 : t->cur_step) % t->spbar) / t->spb) + 1;
            n = put_uint(pos, 1, (unsigned)(page + 1));
            pos[n++] = '.';
            n += put_uint(pos + n, 1, (unsigned)beat);
            pos[n] = 0;
            SW_(o->ll, o->has_l, snd_of(t->inst_l)->name);
            SW_(o->lv, o->has_l, t->undo_has[t->inst_l] ? "HOLD=REDO" : pos);
            {
                char bp[12] = {0};
                n = put_uint(bp, 3, bpm);
                bp[n++]=' '; bp[n++]='B'; bp[n++]='P'; bp[n++]='M'; bp[n]=0;
                SW_(o->rl, o->has_r, "SOUND");
                SW_(o->rv, o->has_r, bp);      /* le tempo se lit ici */
            }
        }
    } else {
        char pos[8];
        int beat = (((t->cur_step < 0 ? 0 : t->cur_step) % t->spbar) / t->spb) + 1;
        n = put_uint(pos, 1, (unsigned)(page + 1));
        pos[n++] = '.';
        n += put_uint(pos + n, 1, (unsigned)beat);
        pos[n] = 0;
        /* UN SEUL libelle par switch et par passe : ecrire celui du mode
           normal puis celui du choix faisait clignoter l'ecran (BUILD26). */
        if (t->sub == SUB_MAIN) {
            SW_(o->ll, o->has_l, t->running ? "STOP" : "START");
            SW_(o->lv, o->has_l, t->running ? pos : (t->tempo_set ? "READY" : "TAP X2"));
        }
        /* tant que c'est arrete le droit tape le tempo, sinon il change de style */
        if (t->sub == SUB_MAIN) {
            SW_(o->rl, o->has_r, t->running ? (t->mode == M_FAV ? "FAV +1" : "STYLE") : (t->sync_src ? "START" : "TAP"));
            if (t->running) { item_name(t, item_cur(t), b); }
            else if (t->sync_src) { n = 0; put_str(b, &n, "SYNC", 8); b[n] = 0; }
            else if (t->tempo_set) {
                n = put_uint(b, 3, bpm); b[n++]=' '; b[n++]='B'; b[n++]='P'; b[n++]='M'; b[n]=0;
            } else { n = 0; put_str(b, &n, "2 CLICKS", 8); b[n] = 0; }
            SW_(o->rv, o->has_r, b);
        } else if (t->sub == SUB_SELECT) {                 /* choix de la paire, facon MFX */
            item_name(t, t->sel_val, b);
            SW_(o->ll, o->has_l, b);
            SW_(o->lv, o->has_l, "BROWSE");
            SW_(o->rl, o->has_r, t->mode == M_FAV ? (t->sel_stage == 0 ? "FAV A" : "FAV B")
                                                   : (t->sel_stage == 0 ? "STYLE 1" : "STYLE 2"));
            SW_(o->rv, o->has_r, "SELECT");
        } else if (t->sub == SUB_PAIRE) {           /* A a gauche, B a droite */
            item_name(t, *pair_a((Trio*)t), b);
            SW_(o->ll, o->has_l, b);
            SW_(o->lv, o->has_l, (t->running && item_cur(t) == *pair_a((Trio*)t)) ? "> PLAYS" : "A");
            item_name(t, *pair_b((Trio*)t), b);
            SW_(o->rl, o->has_r, b);
            SW_(o->rv, o->has_r, (t->running && item_cur(t) == *pair_b((Trio*)t)) ? "> PLAYS" : "HOLD=END");
        }
    }

}
#undef SW_

/* La ligne d'info : l'unite de l'encodeur tempo ET le coin de l'ecran dessine. */
static void info_text(const Trio* t, char* info)
{
    unsigned bpm = (unsigned)(clampf(t->tempo, 40.0f, 200.0f) + 0.5f);
    int n = 0;
    if (t->msg_t > 0.0 && t->msg) {         /* les messages passent par l'info */
        put_str(info, &n, t->msg, 7);
    }
    else if (t->tempo_show > 0.0) {         /* l'encodeur du tempo vient de bouger */
        n = put_uint(info, 3, bpm);
        info[n++] = ' '; info[n++] = 'B'; info[n++] = 'P'; info[n++] = 'M';
    }
    else if (t->sync_src) {                 /* BUILD35 : « SYN:117 », le tempo du looper */
        put_str(info, &n, "SYN:", 7);
        n += put_uint(info + n, 3, bpm);
    }
    else if (!t->tempo_set && t->mode == M_SEQ) put_str(info, &n, "2 HITS", 7);
    else if (!t->tempo_set && is_player(t)) put_str(info, &n, "TAP X2", 7);
    else {
        /* « 3/4:120 » tient pile en sept signes. Au-dela de neuf temps ca
           deborde, on retombe alors sur le tempo seul. */
        int num = t->spbar / t->spb;
        if (num <= 9 && bpm <= 999) {
            n = put_uint(info, 2, (unsigned)num);
            info[n++] = '/';
            n += put_uint(info + n, 1, (unsigned)(t->spb == 2 ? 8 : 4));
            info[n++] = ':';
            n += put_uint(info + n, 3, bpm);
        } else {
            n = put_uint(info, 3, bpm);
            info[n++] = ' '; info[n++] = 'B'; info[n++] = 'P'; info[n++] = 'M';
        }
    }
    info[n] = 0;
}

#include "trio-nav.h"
#include "trio-screen.h"

static void update_screen(Trio* t, uint32_t nframes)
{
    char top[DISP_COLS + 1], bot[DISP_COLS + 1], info[16];
    int cs = t->cur_step < 0 ? 0 : t->cur_step;
    int page = cs / t->spbar;
    int pages = t->total_steps / t->spbar;
    unsigned bpm = (unsigned)(clampf(t->tempo, 40.0f, 200.0f) + 0.5f);
    double dt = (double)nframes / t->sr;
    int n;

    if (pages < 1) pages = 1;
    t->since_refresh += nframes;
    if (t->since_refresh >= t->sr) {          /* oubli du cache 1x/s */
        t->since_refresh = 0.0;
        memset(t->c_label, 0, sizeof(t->c_label));
        memset(t->c_value, 0, sizeof(t->c_value));
        memset(t->c_unit, 0, sizeof(t->c_unit));
    }
    if (t->msg_t > 0.0) { t->msg_t -= dt; if (t->msg_t < 0.0) t->msg_t = 0.0; }
    if (t->tempo_show > 0.0) { t->tempo_show -= dt; if (t->tempo_show < 0.0) t->tempo_show = 0.0; }
    if (t->sel_show > 0.0) { t->sel_show -= dt; if (t->sel_show < 0.0) t->sel_show = 0.0; }
    if (t->posed_t > 0.0) { t->posed_t -= dt; if (t->posed_t < 0.0) t->posed_t = 0.0; }

    /* Tant que l'ecran dessine est la, il couvre tout : libelles, valeurs
       et barres useraient la liaison pour rien. Les LED continuent. Quand
       il s'en va, tout l'ecran texte repart de zero. */
    if (ts_visible(&t->scr)) { t->text_off = 1; goto leds; }
    if (t->text_off) {
        t->text_off = 0;
        memset(t->c_label, 0, sizeof(t->c_label));
        memset(t->c_value, 0, sizeof(t->c_value));
        memset(t->c_unit, 0, sizeof(t->c_unit));
        t->ind_sent = 0; t->addr_dirty = 1; t->led_dirty = 1; t->sel_bar_shown = -1.0f;
    }

    /* Une SEULE ligne de grille : deux curseurs empiles faisaient doublon.
       Sous la barre, la mesure en clair. */
    render(t, page, top, bot);
    set_label(t, P_TEMPO, top);
    {
        char ms[12];
        int k = 0;
        put_str(ms, &k, "BAR ", 8);
        k += put_uint(ms + k, 1, (unsigned)(page + 1));
        ms[k++] = '/';
        k += put_uint(ms + k, 1, (unsigned)pages);
        ms[k] = 0;
        set_value(t, P_TEMPO, ms);
    }

    info_text(t, info);
    set_unit(t, P_TEMPO, info);

    /* Deux barres a deux cadences : celle de la MESURE doit etre fluide, celle
       du CYCLE avance quatre fois plus lentement et n'a pas besoin de l'etre.
       Les envoyer ensemble doublait le trafic et rendait la premiere saccadee. */
    t->since_ind += nframes;
    if (!t->ind_sent || t->since_ind >= t->sr / 15.0) {
        double in_bar = t->step_pos - (double)(page * t->spbar);
        t->since_ind = 0.0;
        set_ind_at(t, P_TEMPO, t->running ? (float)(in_bar / (double)t->spbar) : 0.0f);
    }
    t->since_cycle += nframes;
    if (t->addr_dirty || t->since_cycle >= t->sr / 4.0) {
        t->since_cycle = 0.0;
        set_ind_at(t, P_BARS, t->running ? (float)(t->step_pos / (double)t->total_steps) : 0.0f);
    }

    /* seconde zone : vue d'ensemble, nom du style et position mesure.temps */
    {
        char p2[16];
        int beat = (((t->cur_step < 0 ? 0 : t->cur_step) % t->spbar) / t->spb) + 1;
        n = 0;
        if (t->sel_show > 0.0) {               /* on regle un instrument */
            put_str(p2, &n, snd_of(t->sel_cur)->name, 8);
        } else {
            put_str(p2, &n, t->mode == M_RYTHME ? STYLES[t->style].name
                          : t->mode == M_FAV ? FAV_NAMES[t->fav_cur < 0 ? 0 : t->fav_cur]
                                                : snd_of(t->inst_l)->name, 8);
        }
        p2[n] = 0;
        if (t->sel_show <= 0.0 && (t->mode == M_RYTHME || t->mode == M_FAV)
            && pv(t, P_ACC_ON) > 0.5f) {
            /* la tonalite remplace le nom ICI, au lieu d'une seconde ecriture
               du meme libelle plus bas dans la passe */
            char k[10];
            int key = (int)clampf(pv(t, P_KEY), 0.0f, (float)(NKEYS - 1));
            n = 0;
            put_str(k, &n, KEY_NAME[key % 12], 8);
            if (key >= 12) put_str(k, &n, "M", 8);
            k[n++] = ' ';
            put_str(k, &n, GRIDS[(int)clampf(pv(t, P_ACC_STYLE), 0.0f, (float)(NACC-1))].name, 8);
            k[n] = 0;
            set_label(t, P_BARS, k);
        } else set_label(t, P_BARS, p2);
        if (t->sel_show > 0.0) {               /* « ON 85 » ou « COUPE » */
            n = 0;
            if (t->inst_mute[t->sel_cur]) put_str(p2, &n, "MUTED", 9);
            else {
                put_str(p2, &n, "ON ", 9);
                n += put_uint(p2 + n, 3, (unsigned)(t->inst_vol[t->sel_cur] * 100.0f + 0.5f));
            }
            p2[n] = 0;
            set_value(t, P_BARS, p2);
        } else {
        n = 0;
        p2[n++] = 'M';
        n += put_uint(p2 + n, 1, (unsigned)(page + 1));
        p2[n++] = '/';
        n += put_uint(p2 + n, 1, (unsigned)pages);
        p2[n++] = ' ';
        p2[n++] = 'T';
        n += put_uint(p2 + n, 1, (unsigned)beat);
        p2[n] = 0;
        set_value(t, P_BARS, p2);          /* « M2/4 T3 » : mesure 2 sur 4, temps 3 */
        }
        n = 0;
        if (t->posed_t > 0.0) {                 /* « SET2.3 » : where the hit was laid */
            int pb = ((t->posed_at % t->spbar) / t->spb) + 1;
            n = 0;
            put_str(p2, &n, "SET", 7);
            n += put_uint(p2 + n, 1, (unsigned)(t->posed_at / t->spbar + 1));
            p2[n++] = '.';
            n += put_uint(p2 + n, 1, (unsigned)pb);
        }
        else if (t->mode == M_SEQ) {           /* signature et longueur */
            n = put_uint(p2, 2, (unsigned)(t->spbar / t->spb));
            p2[n++] = '/';
            n += put_uint(p2 + n, 1, (unsigned)(t->spb == 2 ? 8 : 4));
            p2[n++] = ' ';
            n += put_uint(p2 + n, 1, (unsigned)pages);
            p2[n++] = 'M';
        }
        else { n = put_uint(p2, 3, bpm); p2[n++] = ' ';
               n += put_uint(p2 + n, 1, (unsigned)pages); put_str(p2, &n, "M", 7); }
        p2[n] = 0;
        set_unit(t, P_BARS, p2);
    }

    /* --- l'encodeur de volume : nom du son, volume, barre, etat --- */
    {
        char v[12];
        int k = 0;
        put_str(v, &k, snd_of(t->sel_cur)->name, 8); v[k] = 0;
        set_label(t, P_SEL_VOL, v);
        k = 0; put_str(v, &k, "VOL ", 8);
        k += put_uint(v + k, 3, (unsigned)(t->inst_vol[t->sel_cur] * 100.0f + 0.5f));
        v[k] = 0;
        set_value(t, P_SEL_VOL, v);
        set_unit(t, P_SEL_VOL, t->inst_mute[t->sel_cur] ? "MUTED" : "IN LOOP");
        if (t->sel_bar_shown != t->inst_vol[t->sel_cur] || t->addr_dirty) {
            t->sel_bar_shown = t->inst_vol[t->sel_cur];
            set_ind_at(t, P_SEL_VOL, t->inst_vol[t->sel_cur]);
        }
    }

    /* encodeur FAVORI : « FAV 3 », « 3/4 x2 » ou « VIDE », et son etat */
    {
        int f = t->fav_sel;
        char v[12];
        set_label(t, P_FAV_SLOT, FAV_NAMES[f]);
        if (t->fav[f].used) {
            n = put_uint(v, 2, t->fav[f].num); v[n++] = '/';
            n += put_uint(v + n, 1, t->fav[f].den); v[n++] = ' '; v[n++] = 'x';
            n += put_uint(v + n, 1, t->fav[f].bars); v[n] = 0;
        } else { n = 0; put_str(v, &n, "EMPTY", 8); v[n] = 0; }
        set_value(t, P_FAV_SLOT, v);
        set_unit(t, P_FAV_SLOT, (lm(t) == M_FAV && t->running && f == t->fav_cur) ? "PLAYING"
                              : (t->mode == M_SEQ && t->sub == SUB_TRANSPORT) ? "SAVE" : "");
    }

    {
        SwTexts o;
        sw_texts(t, &o);
        /* le switch 1 de la page est celui qui choisit (comme HIT R), le 2 celui qui joue (comme HIT L) */
        if (o.has_l) { set_label(t, P_HIT_L, o.ll); set_value(t, P_HIT_L, o.lv);
                       set_label(t, P_SW2, o.ll);   set_value(t, P_SW2, o.lv); }
        if (o.has_r) { set_label(t, P_HIT_R, o.rl); set_value(t, P_HIT_R, o.rv);
                       set_label(t, P_SW1, o.rl);   set_value(t, P_SW1, o.rv); }
    }
    /* BUILD38 : les trois encodeurs generiques, lisibles meme sans ecran dessine */
    {
        char v[16], k2[8];
        int n2 = 0;
        set_label(t, P_ENC1, "SETTING");
        set_value(t, P_ENC1, NAV[t->nav_sel].shortn);
        set_label(t, P_ENC2, NAV[t->nav_sel].shortn);
        nav_value(t, t->nav_sel, v); v[8] = 0;
        set_value(t, P_ENC2, v);
        set_label(t, P_ENC3, "TEMPO");
        n2 = put_uint(k2, 3, (unsigned)(clampf(t->tempo, 40.0f, 200.0f) + 0.5f)); k2[n2] = 0;
        set_value(t, P_ENC3, k2);
        set_unit(t, P_ENC3, "BPM");
        {
            float f = nav_frac(t, t->nav_sel);
            if (t->addr_dirty || f != t->nav_bar_shown) { t->nav_bar_shown = f; set_ind_at(t, P_ENC2, f); }
            float f1 = (float)t->nav_sel / (float)(NAV_N - 1);
            float f3 = (clampf(t->tempo, 40.0f, 200.0f) - 40.0f) / 160.0f;
            if (t->addr_dirty || f1 != t->nav_bar1_shown) { t->nav_bar1_shown = f1; set_ind_at(t, P_ENC1, f1); }
            if (t->addr_dirty || f3 != t->nav_bar3_shown) { t->nav_bar3_shown = f3; set_ind_at(t, P_ENC3, f3); }
        }
    }

    /* LED : fixes rafraichies par le code d'appel, clignotement recale par mesure */
    t->addr_dirty = 0;
leds:

    if (t->led_beat) {
        /* La luminosite ne distingue rien sur cette machine : il faut deux
           couleurs a canal unique, jamais une mixee comme le jaune. */
        LV2_HMI_LED_Colour c = t->beat_strong ? LV2_HMI_LED_Colour_Green
                                              : LV2_HMI_LED_Colour_Blue;
        t->led_beat = 0;
        t->led_dirty = 0;
        /* C'est le switch du TEMPO qui bat : on voit le tap sans le chercher. */
        if (can_write(t, P_HIT_R, LV2_HMI_AddressingCapability_LED))
            t->hmi->set_led_with_blink(t->hmi->handle, t->w[P_HIT_R].addr, c,
                                       LV2_HMI_LED_Blink_None, 0);
        if (can_write(t, P_SW1, LV2_HMI_AddressingCapability_LED))
            t->hmi->set_led_with_blink(t->hmi->handle, t->w[P_SW1].addr, c,
                                       LV2_HMI_LED_Blink_None, 0);
    } else if (t->led_dirty) {
        /* green = it runs, red = it runs and the foot records (SEQ, outside
           the transport), blue = the switch that chooses ; never a mixed colour */
        LV2_HMI_LED_Colour cl = !t->running ? LV2_HMI_LED_Colour_Off
                              : (t->mode == M_SEQ && t->sub != SUB_TRANSPORT) ? LV2_HMI_LED_Colour_Red
                              : LV2_HMI_LED_Colour_Green;
        LV2_HMI_LED_Colour cr = LV2_HMI_LED_Colour_Blue;
        t->led_dirty = 0;
        t->led_rearm = 0;
        if (can_write(t, P_HIT_L, LV2_HMI_AddressingCapability_LED))
            t->hmi->set_led_with_blink(t->hmi->handle, t->w[P_HIT_L].addr, cl,
                                       LV2_HMI_LED_Blink_None, 0);
        if (can_write(t, P_SW2, LV2_HMI_AddressingCapability_LED))
            t->hmi->set_led_with_blink(t->hmi->handle, t->w[P_SW2].addr, cl,
                                       LV2_HMI_LED_Blink_None, 0);
        if (can_write(t, P_HIT_R, LV2_HMI_AddressingCapability_LED))
            t->hmi->set_led_with_blink(t->hmi->handle, t->w[P_HIT_R].addr, cr,
                                       LV2_HMI_LED_Blink_None, 0);
        if (can_write(t, P_SW1, LV2_HMI_AddressingCapability_LED))
            t->hmi->set_led_with_blink(t->hmi->handle, t->w[P_SW1].addr, cr,
                                       LV2_HMI_LED_Blink_None, 0);
    }
}

/* ---------------- moteur ---------------- */
/* Une voix d'accompagnement : on la pose et on note quand la couper. */
static void acc_note(Trio* t, int st, uint32_t frame, int note, int dur, uint8_t vel)
{
    int i, slot = -1;
    if (note < 24 || note > 96) return;
    for (i = 0; i < CHORD_VOICES; i++) if (!t->chord_note[i]) { slot = i; break; }
    if (slot < 0) {                       /* plus de place : on libere la plus vieille */
        slot = 0;
        midi_send(t, 1, frame, 0x80, t->chord_note[0], 0);
    }
    midi_send(t, 1, frame, 0x90, (uint8_t)note, vel);
    t->chord_note[slot] = (uint8_t)note;
    t->chord_off[slot] = (st + (dur < 1 ? 1 : dur)) % (t->total_steps ? t->total_steps : 1);
}

/* Les huit facons de jouer l'accord. Le rock de guitare, c'est basse-accord :
   la fondamentale sur 1, l'accord sur 2, la quinte sur 3, l'accord sur 4. */
static void accompaniment(Trio* t, int st, uint32_t frame)
{
    uint8_t notes[CHORD_VOICES];
    int nn = 0, v;
    int voicing = (int)clampf(pv(t, P_ACC_VOICING), 0.0f, (float)(NVOICING - 1));
    int in_bar = st % t->spbar;
    int beat = in_bar / t->spb;
    int on_beat = (in_bar % t->spb) == 0;
    int on_off = t->spb >= 2 && (in_bar % t->spb) == t->spb / 2;
    int bar_start = in_bar == 0;

    if (bar_start) {
        chords_all_off(t, frame);
        chord_of_bar(t, t->acc_bar, notes, &nn);
        {
            int sum = 0, k;
            for (k = 0; k < nn; k++) sum += notes[k];
            if (nn) t->voice_center = sum / nn;    /* pour lier l'accord suivant */
        }
    } else {
        chord_of_bar(t, t->acc_bar, notes, &nn);
    }
    if (nn <= 0) return;

    switch (voicing) {
    case 0:                                  /* PLAQUE : tenu toute la mesure */
        if (bar_start) for (v = 0; v < nn; v++) acc_note(t, st, frame, notes[v], t->spbar, 76);
        break;
    case 1:                                  /* ARPEGE : une note par temps */
        if (on_beat) acc_note(t, st, frame, notes[beat % nn], t->spb, 74);
        break;
    case 2:                                  /* POMPE : accord bref sur chaque temps */
        if (on_beat) for (v = 0; v < nn; v++) acc_note(t, st, frame, notes[v], t->spb / 2, 84);
        break;
    case 3:
        /* BASSE-ACCORD en CROCHES : la basse tombe sur le temps, l'accord
           entre les temps. Tout poser sur les temps donnait une pompe raide
           qui ne ressemblait pas a une guitare. */
        if (on_beat) {
            int bass = ((beat % 2) == 0 || nn < 3) ? notes[0] - 12 : notes[2] - 12;
            acc_note(t, st, frame, bass, t->spb / 2, 92);
        }
        if (on_off)
            for (v = 1; v < nn; v++) acc_note(t, st, frame, notes[v], t->spb / 2, 76);
        break;
    case 4:                                  /* CHARLESTON : accord sur le contretemps */
        if (bar_start) acc_note(t, st, frame, notes[0] - 12, t->spb, 86);
        if (on_off) for (v = 1; v < nn; v++) acc_note(t, st, frame, notes[v], t->spb / 2, 80);
        break;
    case 5:                                  /* BALLADE : basse sur 1, accord tenu */
        if (bar_start) acc_note(t, st, frame, notes[0] - 12, t->spbar, 84);
        if (on_beat && beat == 1)
            for (v = 1; v < nn; v++) acc_note(t, st, frame, notes[v], t->spbar - t->spb, 70);
        break;
    case 6:                                  /* TRAVIS : basses alternees, accord entre */
        if (on_beat && (beat % 2) == 0)
            acc_note(t, st, frame, (beat == 0 ? notes[0] : notes[nn > 2 ? 2 : 0]) - 12,
                     t->spb, 88);
        if (on_off) acc_note(t, st, frame, notes[1 + ((in_bar / (t->spb / 2)) % (nn - 1))],
                             t->spb / 2, 72);
        break;
    default:                                 /* VALSE : basse sur 1, accord sur 2 et 3 */
        if (on_beat) {
            if (beat == 0) acc_note(t, st, frame, notes[0] - 12, t->spb, 88);
            else for (v = 1; v < nn; v++) acc_note(t, st, frame, notes[v], t->spb, 74);
        }
        break;
    }
}

static void on_step(Trio* t, int st, uint32_t frame)
{
    int i;
    float lvl = clampf(pv(t, P_METRO), 0.0f, 1.0f);
    int perc_midi = pv(t, P_PERC_MIDI) > 0.5f;

    /* couper les notes d'accord arrivees a echeance */
    for (i = 0; i < CHORD_VOICES; i++)
        if (t->chord_note[i] && t->chord_off[i] == st) {
            midi_send(t, 1, frame, 0x80, t->chord_note[i], 0);
            t->chord_note[i] = 0;
            t->chord_off[i] = -1;
        }

    /* Compteur de mesures de l'accompagnement, independant du motif, et
       battement des temps pour la diode. A tenir AVANT l'accord. */
    if ((st % t->spbar) == 0) {
        if (t->bar_seen) t->acc_bar++;
        t->bar_seen = 1;
    }
    if (st % t->spb == 0) {
        t->led_beat = 1;
        t->beat_strong = (st % t->spbar) == 0;
    }
    if (st == 0 && t->countin > 0) t->countin--;

    if ((lm(t) == M_RYTHME || lm(t) == M_FAV) && pv(t, P_ACC_ON) > 0.5f) accompaniment(t, st, frame);

    if (lm(t) == M_FAV) {                      /* un favori : sa grille, sans metronome */
        const PatRow* P = src_pat(t);
        if (!fav_ok(t)) return;
        for (i = 0; i < NSND; i++)
            if (P[i][st] && is_on(t, i)) {
                voice_start(t, i);
                if (perc_midi) {
                    midi_send(t, 0, frame, 0x99, PERC_GM[i], 100);
                    midi_send(t, 0, frame, 0x89, PERC_GM[i], 0);
                }
            }
        return;
    }

    if (lm(t) == M_RYTHME) {
        uint16_t m = STYLES[t->style].pat[st % STEPS_PER_BAR];
        for (i = 0; i < NSND; i++)
            if ((m & (uint16_t)(1u << i)) && is_on(t, i)) {
                voice_start(t, i);
                if (perc_midi) {
                    midi_send(t, 0, frame, 0x99, PERC_GM[i], 100);
                    midi_send(t, 0, frame, 0x89, PERC_GM[i], 0);
                }
            }
        return;
    }
    if (lvl > 0.0f && t->mode != M_PERCU && st % t->spb == 0)   /* metronome, sauf sous les mains en PERCU */
        voice_start(t, (st % t->spbar == 0) ? METRO_STRONG : METRO_WEAK);
    for (i = 0; i < NSND; i++)
        if (t->pattern[i][st] && is_on(t, i)) {
            if (t->skip_once[i][st]) { t->skip_once[i][st] = 0; continue; }
            voice_start(t, i);
            if (perc_midi) {
                midi_send(t, 0, frame, 0x99, PERC_GM[i], 100);
                midi_send(t, 0, frame, 0x89, PERC_GM[i], 0);
            }
        }
}

/* ---------------- BUILD35 : synchro sur le looper ----------------
   Deux entrees, une seule regle : TRIO suit la CV si elle tourne, sinon
   l'horloge MIDI si elle tourne, sinon il joue seul comme avant.
   - CV : 0 V = looper a l'arret ; de 0,05 a 10 V = position dans le tour
     (un tour = 4 noires). Precise a l'echantillon.
   - MIDI : Start, 24 ticks par noire, Stop. Entre deux ticks la position
     est interpolee, sans jamais depasser le tick suivant.
   La position de TRIO en DERIVE (jamais de compteur qui glisse) : le pas
   courant est la position du looper, multipliee par le reglage SYNC. */
#define CLK_MAXEV 96


static double sync_mult(const Trio* t, double bpm)
{
    int m = (int)(pv(t, P_SYNC) + 0.5f);
    double k = 1.0;
    if (m == SY_HALF) return 0.5;
    if (m == SY_ONE) return 1.0;
    if (m == SY_DOUBLE) return 2.0;
    if (bpm <= 0.0) return 1.0;
    while (bpm * k < 70.0 && k < 4.0) k *= 2.0;       /* une boucle de deux mesures */
    while (bpm * k > 180.0 && k > 0.25) k *= 0.5;     /* une boucle d'une demi-mesure */
    return k;
}

static void clk_midi(Trio* t, const uint8_t* m)
{
    switch (m[0]) {
    case 0xFA: t->m_wait = 1; t->m_run = 0; t->m_spp = 0; break;      /* Start    */
    case 0xFB: t->m_wait = 1; t->m_run = 0; break;                    /* Continue */
    case 0xF2: t->m_spp = ((long)(m[2] & 0x7F) << 7 | (long)(m[1] & 0x7F)) * 6; break;
    case 0xFC:                                                        /* Stop     */
        if (t->m_run || t->m_wait) t->m_stopped = 1;
        t->m_run = 0; t->m_wait = 0;
        break;
    case 0xF8:                                                        /* Clock    */
        if (t->m_wait) {
            t->m_wait = 0; t->m_run = 1;
            t->m_tick = t->m_spp; t->m_last = t->abs_n;
        } else if (t->m_run) {
            double d = t->abs_n - t->m_last;
            if (d > 0.0) {
                if (t->m_per <= 0.0 || d > t->m_per * 3.0 || d < t->m_per * 0.33) t->m_per = d;
                else t->m_per += 0.25 * (d - t->m_per);
            }
            t->m_tick++; t->m_last = t->abs_n;
        }
        break;
    }
}

static void clk_cv(Trio* t, float v)
{
    if (v < 0.025f) {                          /* 0 V : le looper s'est arrete */
        if (t->c_run) t->c_stopped_flag = 1;
        t->c_run = 0; t->c_prev = v; t->c_seen = 1;
        return;
    }
    if (!t->c_run) {
        /* il faut qu'elle MONTE : une tension fixe n'est pas une horloge */
        if (t->c_seen && v > t->c_prev && t->c_prev >= 0.025f) {
            t->c_run = 1; t->c_wraps = 0; t->c_wrap_at = 0.0;
            t->c_per = 0.0; t->c_slope = 0.0; t->c_last_move = t->abs_n;
        }
        t->c_prev = v; t->c_seen = 1;
        return;
    }
    {
        float d = v - t->c_prev;
        if (d < -5.0f) {                       /* le tour recommence */
            t->c_wraps++;
            if (t->c_wrap_at > 0.0) t->c_per = t->abs_n - t->c_wrap_at;
            t->c_wrap_at = t->abs_n;
            t->c_last_move = t->abs_n;
        } else if (d > 0.0f) {
            t->c_slope = t->c_slope > 0.0 ? t->c_slope + 0.002 * ((double)d - t->c_slope) : (double)d;
            t->c_last_move = t->abs_n;
        }
    }
    if (t->abs_n - t->c_last_move > 0.05 * t->sr) t->c_run = 0;   /* elle ne bouge plus */
    t->c_prev = v;
}

/* une fois par echantillon, apres les entrees */
static void sync_update(Trio* t)
{
    int m = (int)(pv(t, P_SYNC) + 0.5f);
    int src = 0;
    double bpm = 0.0, beat = 0.0;

    if (t->m_run && t->abs_n - t->m_last > (t->m_per * 4.0 > 0.5 * t->sr ? t->m_per * 4.0 : 0.5 * t->sr))
        t->m_run = 0;                          /* les ticks ont disparu : on continue seul */
    if (m != SY_OFF) { if (t->c_run) src = 2; else if (t->m_run) src = 1; }
    if (m != t->sync_mode_prev) { t->sync_mode_prev = m; t->ext_k_set = 0; }

    if (src && !t->sync_src) t->ext_k_set = 0;           /* un depart : on refige */
    if (src == 2) {
        double fr = ((double)t->c_prev - 0.05) / 9.95, per;
        if (fr < 0.0) fr = 0.0;
        if (fr > 0.999999) fr = 0.999999;
        beat = ((double)t->c_wraps + fr) * 4.0;
        per = t->c_per > 0.0 ? t->c_per : (t->c_slope > 0.0 ? 9.95 / t->c_slope : 0.0);
        if (per > 0.0) bpm = 240.0 * t->sr / per;
    } else if (src == 1) {
        double per = t->m_per > 0.0 ? t->m_per : t->sr * 60.0 / ((double)t->tempo * 24.0);
        double fr = (t->abs_n - t->m_last) / per;
        if (fr > 0.999) fr = 0.999;
        if (fr < 0.0) fr = 0.0;
        beat = ((double)t->m_tick + fr) / 24.0;
        if (t->m_per > 0.0) bpm = 60.0 * t->sr / (24.0 * t->m_per);
    }
    if (src) {
        if (!t->ext_k_set) { t->ext_k = sync_mult(t, bpm); if (bpm > 0.0) t->ext_k_set = 1; }
        t->ext_beat = beat;
        if (bpm > 0.0) {
            t->ext_bpm = bpm;
            t->tempo = clampf((float)(bpm * t->ext_k), 40.0f, 200.0f);
        }
        t->tempo_set = 1;
    }

    if (src && !t->sync_src) {                 /* le looper part : TRIO le suit */
        int was = t->running;
        t->sync_src = src;
        t->step_pos = fmod_pos(t->ext_beat * t->ext_k * (double)t->spb, (double)t->total_steps);
        if (t->learn == 1) t->learn = 0;       /* un tempo a moitie tape n'a plus de sens */
        /* A loop that was running goes on, on the looper's time. One that
           was not waits for the foot: the looper starting does not start
           TRIO (build 38 did, whenever it had something to play). */
        if (was) {
            if (t->mode == M_FAV && !item_ok(t, t->fav_cur)) player_can_start(t);
            start_from_zero(t);
        }
        flash(t, "SYNC");
        t->led_dirty = 1;
    } else if (!src && t->sync_src) {          /* le looper s'arrete, ou disparait */
        t->sync_src = 0;
        if (t->m_stopped || t->c_stopped_flag) {
            if (t->running) { t->running = 0; flash(t, "STOP"); }
        } else flash(t, WORD_ALONE);
        t->led_dirty = 1;
    }
    t->m_stopped = 0; t->c_stopped_flag = 0;
    t->sync_src = src;
}

/* ---------------- LV2 ---------------- */
static LV2_Handle instantiate(const LV2_Descriptor* d, double rate,
                              const char* path, const LV2_Feature* const* f)
{
    Trio* t; int i;
    (void)d; (void)path;
    t = (Trio*)calloc(1, sizeof(Trio));
    if (!t) return NULL;
    t->sr = rate > 0.0 ? rate : 48000.0;
    t->neutral = 0.0f;
    for (i = 0; i < P_COUNT; i++) t->ctl[i] = &t->neutral;
    t->tempo = 100.0f;
    t->total_steps = STEPS_PER_BAR * 2;
    t->spb = 4; t->spbar = STEPS_PER_BAR;
    t->spstep = t->sr * 60.0 / (100.0 * 4.0);
    t->pend_mode = -1;
    t->prov_inst = -1;
    t->voice_center = 60;
    t->tap_last = -10.0;
    t->led_dirty = 1;
    for (i = 0; f && f[i]; i++) {
        if (!strcmp(f[i]->URI, LV2_HMI__WidgetControl))
            t->hmi = (LV2_HMI_WidgetControl*)f[i]->data;
        else if (!strcmp(f[i]->URI, LV2_URID__map))
            t->map = (LV2_URID_Map*)f[i]->data;
        else if (!strcmp(f[i]->URI, LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI))
            t->kx = (LV2_ControlInputPort_Change_Request*)f[i]->data;
        else if (!strcmp(f[i]->URI, ALABS_HMI__WidgetDraw) && f[i]->data) {
            const ALABS_HMI_WidgetDraw* wd = (const ALABS_HMI_WidgetDraw*)f[i]->data;
            if (wd->size >= ALABS_HMI_WIDGETDRAW_SIZE_BASE && wd->draw_bitmap) t->scr.draw = wd;
        }
    }
    t->notch = 0.05f;
    t->kx_pending_port = -1;
    if (t->map) {                        /* sans map, pas de MIDI, mais on tourne */
        t->urid_midi = t->map->map(t->map->handle, LV2_MIDI__MidiEvent);
        t->urid_favs = t->map->map(t->map->handle, TRIO_URI "#favs");
        t->urid_pair = t->map->map(t->map->handle, TRIO_URI "#pair");
        t->urid_chunk = t->map->map(t->map->handle, LV2_ATOM__Chunk);
        t->urid_atom_seq = t->map->map(t->map->handle, LV2_ATOM__Sequence);
        lv2_atom_forge_init(&t->forge_perc, t->map);
        lv2_atom_forge_init(&t->forge_chord, t->map);
    }
    for (i = 0; i < CHORD_VOICES; i++) t->chord_off[i] = -1;
    return (LV2_Handle)t;
}

static void connect_port(LV2_Handle h, uint32_t p, void* data)
{
    Trio* t = (Trio*)h;
    if (p >= (uint32_t)P_COUNT) return;
    if (p == P_IN) t->in = (const float*)data;
    else if (p == P_OUT) { t->out = (float*)data; t->out_ok = data != NULL; }
    else if (p == P_MIDI_PERC) t->seq_perc = (LV2_Atom_Sequence*)data;
    else if (p == P_MIDI_CHORD) t->seq_chord = (LV2_Atom_Sequence*)data;
    else if (p == P_CLK_MIDI) t->clk_seq = (const LV2_Atom_Sequence*)data;
    else if (p == P_CLK_CV) t->clk_cv = (const float*)data;      /* un bloc, pas un reglage */
    else if (p >= P_G_MODE && p <= P_G_SYNC) t->gout[p] = (float*)data;   /* sorties d ecran seulement */
    else if (data) t->ctl[p] = (const float*)data;
    else t->ctl[p] = data ? (const float*)data : &t->neutral;
}

static void activate(LV2_Handle h)
{
    Trio* t = (Trio*)h;
    int i;
    t->step_pos = 0.0; t->cur_step = 0; t->running = 0;
    t->prev_l = t->prev_r = 0.0f;
    t->held_l = t->held_r = 0.0; t->fired_l = 0;
    t->now_s = 0.0; t->tap_last = -10.0; t->tap_n = 0;
    t->tempo_set = 0; t->sub = SUB_MAIN; t->pend_mode = -1;
    t->ind_sent = 0; t->since_ind = t->since_cycle = t->since_refresh = 0.0;
    t->led_dirty = 1; t->msg = NULL; t->msg_t = 0.0;
    t->led_beat = 0; t->countin = 0; t->posed_t = 0.0; t->posed_at = -1;
    t->sel_stage = 0; t->sel_val = 0; t->tap_count = 0; t->arm_at = 0.0;
    t->voice_center = 60;
    t->prov_inst = -1; t->prov_step = 0;
    t->learn = 0; t->learn_t0 = 0.0;
    memset(t->undo_has, 0, sizeof(t->undo_has));
    memset(t->pattern, 0, sizeof(t->pattern));
    memset(t->skip_once, 0, sizeof(t->skip_once));
    for (i = 0; i < NUM_VOICES; i++) t->voices[i].active = 0;
}

/* ---------------- ecran vivant du GUI web ---------------- */
static void gset(Trio* t, int p, float v) { if (t->gout[p]) *t->gout[p] = v; }

static int chord_code(const Trio* t, int bar)
{
    int key = (int)clampf(pv(t, P_KEY), 0.0f, (float)(NKEYS - 1));
    int sty = (int)clampf(pv(t, P_ACC_STYLE), 0.0f, (float)(NACC - 1));
    int hold = (int)clampf(pv(t, P_ACC_HOLD), 1.0f, 4.0f);
    int color = (int)clampf(pv(t, P_ACC_COLOR), 0.0f, 3.0f);
    const Grid* g = &GRIDS[sty];
    int idx = (bar / (hold < 1 ? 1 : hold)) % g->len;
    Chord c = (key >= 12) ? g->min[idx] : g->maj[idx];
    return ((key % 12) + c.root) % 12 + 12 * (int)c.q + 48 * color;
}

/* Battement d'ecran : mod-ui ne transmet une sortie au GUI que lorsqu'elle
   CHANGE, et les valeurs renvoyees a l'ouverture de la page arrivent souvent
   avant que le script soit pret - elles sont perdues. Au repos plus rien ne
   change et l'ecran reste vide. Une fois par seconde, on ecrit donc -2
   (valeur que le script ignore) pendant UN bloc, puis les vraies valeurs au
   bloc suivant : mod-host voit deux changements et retransmet tout. */
#define G_BEAT_S 1.0
static void gui_out(Trio* t, double dt)
{
    int spbar = t->spbar > 0 ? t->spbar : 16;
    int bars = t->total_steps / spbar;
    int st = t->cur_step < 0 ? 0 : t->cur_step;
    int bar = t->running ? st / spbar : 0;
    int base = bar * spbar, k, i, n = 0;
    int lanes[G_NLANES];

    t->g_beat_t += dt;
    if (t->g_beat_t >= G_BEAT_S) {
        t->g_beat_t = 0.0;
        for (k = P_G_MODE; k <= P_G_SYNC; k++) gset(t, k, -2.0f);
        return;
    }
    if (bars < 1) bars = 1;
    gset(t, P_G_MODE, (float)t->mode);
    gset(t, P_G_STATE, (float)(t->running | (t->sub << 1) | (t->tempo_set << 3) | (t->learn << 4)
                               | ((t->sel_stage & 1) << 6) | ((lm(t) == M_RYTHME) << 7)
                               | ((t->save_arm_t > 0.0) << 8) | ((lm(t) == M_FAV) << 9)));
    gset(t, P_G_STYLE, (float)t->style);
    gset(t, P_G_STYLE_A, (float)t->style_a);
    gset(t, P_G_STYLE_B, (float)t->style_b);
    {
        int f, used = 0, fs = t->fav_sel;
        for (f = 0; f < NFAV; f++) if (t->fav[f].used) used |= 1 << f;
        gset(t, P_G_FAV, (float)t->fav_cur);
        gset(t, P_G_FAV_SEL, (float)fs);
        gset(t, P_G_FAV_USED, (float)used);
        gset(t, P_G_FAV_A, (float)t->fav_a);
        gset(t, P_G_FAV_B, (float)t->fav_b);
        gset(t, P_G_FAV_GEOM, t->fav[fs].used ? (float)(t->fav[fs].num | (t->fav[fs].den << 4) | (t->fav[fs].bars << 8)) : 0.0f);
    }
    gset(t, P_G_STEP, t->running ? (float)(st - base) : -1.0f);
    gset(t, P_G_BAR, (float)bar);
    gset(t, P_G_GEOM, (float)(spbar | (t->spb << 6) | (bars << 9)));
    gset(t, P_G_INST, (float)t->inst_l);
    gset(t, P_G_INST_R, (float)t->inst_r);
    gset(t, P_G_SEL, t->sub == SUB_SELECT ? (float)t->sel_val : -1.0f);
    gset(t, P_G_BPM, (float)(int)(clampf(t->tempo, 40.0f, 200.0f) + 0.5f));
    gset(t, P_G_SYNC, (float)t->sync_src);
    gset(t, P_G_CHORD, ((lm(t) == M_RYTHME || lm(t) == M_FAV) && pv(t, P_ACC_ON) > 0.5f)
                       ? (float)chord_code(t, t->running ? t->acc_bar : 0) : -1.0f);
    gset(t, P_G_HITS, (float)(t->hits_l | (t->hits_r << 8)));

    /* les pistes : en RYTHMES les sons du style, sinon le son courant puis
       tout son qui a au moins un coup quelque part dans la boucle */
    if (lm(t) == M_RYTHME) {
        uint16_t used = 0;
        for (k = 0; k < STEPS_PER_BAR; k++) used |= STYLES[t->style].pat[k];
        for (i = 0; i < NSND && n < G_NLANES; i++)
            if (used & (uint16_t)(1u << i)) lanes[n++] = i;
    } else {
        const PatRow* P = src_pat(t);
        if (lm(t) == M_SEQ) lanes[n++] = t->inst_l;   /* en SEQ, le son courant d'abord */
        for (i = 0; i < NSND && n < G_NLANES; i++) {
            if (lm(t) == M_SEQ && i == t->inst_l) continue;
            for (k = 0; k < t->total_steps; k++) if (P[i][k]) { lanes[n++] = i; break; }
        }
    }
    for (k = 0; k < G_NLANES; k++) {
        uint32_t a = 0, b = 0;
        int p = P_G_LANE + k * 3;
        if (k >= n) { gset(t, p, -1.0f); gset(t, p + 1, 0.0f); gset(t, p + 2, 0.0f); continue; }
        for (i = 0; i < spbar && i < 48; i++) {
            int hit;
            if (lm(t) == M_RYTHME)
                hit = (STYLES[t->style].pat[i % STEPS_PER_BAR] & (uint16_t)(1u << lanes[k])) != 0;
            else
                hit = (base + i < t->total_steps) && src_pat(t)[lanes[k]][base + i];
            if (hit) { if (i < 24) a |= 1u << i; else b |= 1u << (i - 24); }
        }
        gset(t, p, (float)lanes[k]);
        gset(t, p + 1, (float)a);
        gset(t, p + 2, (float)b);
    }
}

/* Un declencheur de pedalier MIDI : le son part tout de suite, dans tous les
   modes. En SEQUENCEUR qui tourne (edition), il s'enregistre aussi, comme une
   frappe du pied gauche, sur la croche la plus proche. */
static void pad_hit(Trio* t, int snd)
{
    int perc_midi = pv(t, P_PERC_MIDI) > 0.5f;
    voice_start(t, snd);
    if (perc_midi) {
        midi_send(t, 0, 0, 0x99, PERC_GM[snd], 100);
        midi_send(t, 0, 0, 0x89, PERC_GM[snd], 0);
    }
    if (t->mode == M_SEQ && t->sub == SUB_MAIN && t->running && t->countin == 0) {
        int st = nearest_step(t);
        t->pattern[snd][st] = 1;
        if ((double)st >= t->step_pos) t->skip_once[snd][st] = 1;
        t->undo_has[snd] = 0;
        t->posed_at = st; t->posed_t = 1.2;
    }
}

static void run(LV2_Handle h, uint32_t nframes)
{
    Trio* t = (Trio*)h;
    uint32_t i;
    int v;
    float master;
    double dt = (double)nframes / t->sr;

    update_timing(t);
    master = clampf(pv(t, P_MASTER), 0.0f, 2.0f);

    if (t->map && t->seq_perc) {
        const uint32_t cap = t->seq_perc->atom.size;
        lv2_atom_forge_set_buffer(&t->forge_perc, (uint8_t*)t->seq_perc, cap);
        lv2_atom_forge_sequence_head(&t->forge_perc, &t->frame_perc, 0);
    }
    if (t->map && t->seq_chord) {
        const uint32_t cap = t->seq_chord->atom.size;
        lv2_atom_forge_set_buffer(&t->forge_chord, (uint8_t*)t->seq_chord, cap);
        lv2_atom_forge_sequence_head(&t->forge_chord, &t->frame_chord, 0);
    }
    t->now_s += dt;

    if (t->kx_pending_t > 0.0) {
        t->kx_pending_t -= dt;
    }
    if (t->save_arm_t > 0.0) {
        t->save_arm_t -= dt;
        if (t->save_arm_t < 0.0) t->save_arm_t = 0.0;
        if (t->kx_pending_t <= 0.0) t->kx_pending_port = -1;
    }
    if (t->arm_at > 0.0 && t->now_s >= t->arm_at) {   /* le compte est fini */
        t->arm_at = 0.0;
        t->countin = 0;
        start_from_zero(t);
        flash(t, "GO");
    }

    /* --- declencheurs du pedalier MIDI : front montant (l'hote remet un
       port « trigger » a zero tout seul, un appui = un coup) --- */
    {
        int k;
        for (k = 0; k < NSND; k++) {
            float x = pv(t, pad_port(k));
            if (x > 0.5f && t->pad_prev[k] <= 0.5f) pad_hit(t, k);
            t->pad_prev[k] = x;
        }
    }

    /* --- gestes, une fois par passe --- */
    {
        float l = pv(t, P_HIT_L) > pv(t, P_SW2) ? pv(t, P_HIT_L) : pv(t, P_SW2);   /* BUILD38 */
        if (l > 0.5f) {
            if (t->prev_l <= 0.5f) {
                t->held_l = 0.0; t->fired_l = 0;
                t->hits_l = (t->hits_l + 1) & 255;
                if (in_transport(t)) press_left_transport(t);
                else press_left(t);                    /* le son ne peut pas attendre */
            } else t->held_l += dt;
            if (!t->fired_l && t->held_l >= LONG_S && t->held_l <= LONG_CEIL_S) {
                t->fired_l = 1;
                long_left(t);
            }
        } else {
            if (t->prev_l > 0.5f && !t->fired_l) release_left_short(t);
            t->prov_inst = -1;
            t->held_l = 0.0; t->fired_l = 0;
        }
        t->prev_l = l;
    }
    {
        float r = pv(t, P_HIT_R) > pv(t, P_SW1) ? pv(t, P_HIT_R) : pv(t, P_SW1);
        if (r > 0.5f) {
            if (t->prev_r <= 0.5f) {
                t->held_r = 0.0; t->r_stage = RS_NONE; t->r_fill = 0.0f;
                t->hits_r = (t->hits_r + 1) & 255;
                t->r_defer = !right_sounds(t);              /* decide UNE fois, a l'appui */
                if (!t->r_defer) press_right(t);            /* le son ne peut pas attendre */
            } else t->held_r += dt;
            /* nothing happens while it is held : the hold only says, on
               the screen, what letting go now would do */
            if (t->held_r >= MODE_S) { t->r_stage = RS_MODE; t->r_fill = 0.0f; }
            else if (t->held_r >= LONG_S) { t->r_stage = RS_LONG; t->r_fill = (float)((t->held_r - LONG_S) / (MODE_S - LONG_S)); }
            else if (t->held_r >= HINT_S) { t->r_stage = RS_SHORT; t->r_fill = (float)((t->held_r - HINT_S) / (LONG_S - HINT_S)); }
            else { t->r_stage = RS_NONE; t->r_fill = 0.0f; }
        } else {
            if (t->prev_r > 0.5f && t->held_r <= LONG_CEIL_S) {
                if (t->held_r >= MODE_S) mode_step(t);
                else if (t->held_r >= LONG_S) long_right(t);
                else if (t->r_defer) release_right_short(t);
            }
            t->held_r = 0.0; t->r_stage = RS_NONE; t->r_fill = 0.0f;
        }
        t->prev_r = r;
    }

    /* --- BUILD35 : les messages d'horloge de ce bloc --- */
    {
        uint32_t fr_[CLK_MAXEV]; uint8_t ms_[CLK_MAXEV][3];
        int nev = 0, e = 0;
        if (t->clk_seq && t->map && t->clk_seq->atom.type == t->urid_atom_seq) {
            LV2_ATOM_SEQUENCE_FOREACH(t->clk_seq, ev) {
                const uint8_t* m = (const uint8_t*)(ev + 1);
                if (ev->body.type != t->urid_midi || ev->body.size < 1) continue;
                if (m[0] != 0xF8 && m[0] != 0xFA && m[0] != 0xFB && m[0] != 0xFC && m[0] != 0xF2) continue;
                if (nev >= CLK_MAXEV) break;
                fr_[nev] = ev->time.frames < (int64_t)nframes ? (uint32_t)(ev->time.frames < 0 ? 0 : ev->time.frames) : nframes - 1;
                ms_[nev][0] = m[0];
                ms_[nev][1] = ev->body.size > 1 ? m[1] : 0;
                ms_[nev][2] = ev->body.size > 2 ? m[2] : 0;
                nev++;
            }
        }

    /* --- audio --- */
    for (i = 0; i < nframes; i++) {
        float mix = 0.0f;
        while (e < nev && fr_[e] <= i) { clk_midi(t, ms_[e]); e++; }
        if (t->clk_cv) clk_cv(t, t->clk_cv[i]);
        sync_update(t);
        if (t->sync_src) {
            /* la position vient du looper ; TRIO ne fait que la lire */
            double np = fmod_pos(t->ext_beat * t->ext_k * (double)t->spb, (double)t->total_steps);
            if (np < t->step_pos - 0.5 * (double)t->total_steps && t->pend_mode >= 0) {
                apply_mode(t, t->pend_mode);    /* le mode bascule en fin de cycle */
                np = fmod_pos(t->ext_beat * t->ext_k * (double)t->spb, (double)t->total_steps);
            }
            t->step_pos = np;
            if (t->running) {
                int st = (int)t->step_pos;
                if (st < 0) st = 0;
                if (st >= t->total_steps) st = t->total_steps - 1;
                if (st != t->cur_step) { t->cur_step = st; on_step(t, st, i); }
            }
        } else if (t->running) {
            int st;
            t->step_pos += 1.0 / t->spstep;
            while (t->step_pos >= (double)t->total_steps) {
                t->step_pos -= (double)t->total_steps;
                if (t->pend_mode >= 0) {          /* le mode bascule en fin de cycle */
                    apply_mode(t, t->pend_mode);
                    if (t->step_pos >= (double)t->total_steps) t->step_pos = 0.0;
                }
            }
            st = (int)t->step_pos;
            if (st < 0) st = 0;
            if (st >= t->total_steps) st = t->total_steps - 1;
            if (st != t->cur_step) { t->cur_step = st; on_step(t, st, i); }
        }
        for (v = 0; v < NUM_VOICES; v++) {
            Voice* vo = &t->voices[v];
            int idx; float x, s0, s1;
            if (!vo->active) continue;
            idx = (int)vo->phase;
            if (idx >= vo->len - 1 || vo->env < 0.0002f) { vo->active = 0; continue; }
            s0 = (float)vo->pcm[idx] * (1.0f / 32768.0f);
            s1 = (float)vo->pcm[idx + 1] * (1.0f / 32768.0f);
            x = s0 + (s1 - s0) * (float)(vo->phase - (double)idx);
            vo->tone_z += vo->tone_a * (x - vo->tone_z);
            mix += vo->tone_z * vo->env * vo->gain;
            vo->phase += vo->inc;
            vo->env *= vo->decay_k;
        }
        mix *= master;
        if (mix > 2.0f) mix = 2.0f;
        if (mix < -2.0f) mix = -2.0f;
        if (mix > 1.0f) mix = 1.0f + (mix - 1.0f) * 0.25f;     /* ecreteur doux */
        if (mix < -1.0f) mix = -1.0f + (mix + 1.0f) * 0.25f;
        if (t->out_ok && t->out) t->out[i] = (t->in ? t->in[i] : 0.0f) + mix;
        t->abs_n += 1.0;
    }
    }

    /* un arret ou un changement de mode ne doit pas laisser d'accord tenu */
    if (!t->running || (lm(t) != M_RYTHME && lm(t) != M_FAV) || pv(t, P_ACC_ON) <= 0.5f) {
        int k, any = 0;
        for (k = 0; k < CHORD_VOICES; k++) if (t->chord_note[k]) any = 1;
        if (any) chords_all_off(t, nframes ? nframes - 1 : 0);
    }

    if (t->map && t->seq_perc) lv2_atom_forge_pop(&t->forge_perc, &t->frame_perc);
    if (t->map && t->seq_chord) lv2_atom_forge_pop(&t->forge_chord, &t->frame_chord);

    nav_run(t, dt);
    gui_out(t, dt);
    update_screen(t, nframes);
    ts_name_ports(&t->scr, t);
    ts_tick(&t->scr, t, dt);
}

static void deactivate(LV2_Handle h) { (void)h; }
static void cleanup(LV2_Handle h) { free(h); }

static void hmi_addressed(LV2_Handle h, uint32_t index, LV2_HMI_Addressing a,
                          const LV2_HMI_AddressingInfo* info)
{
    Trio* t = (Trio*)h;
    if (index >= (uint32_t)P_COUNT) return;
    t->w[index].addr = a;
    t->w[index].caps = info ? (uint32_t)info->caps : 0u;
    t->w[index].used = 1;
    if (index >= (uint32_t)P_ENC1 && index <= (uint32_t)P_ENC3) {   /* BUILD38 : le pas d'un cran */
        int e = (int)index - P_ENC1;
        float span = info ? info->max - info->min : 0.0f;
        if (span < 0.0f) span = -span;
        t->enc_notch[e] = (info && info->steps > 1 && span > 0.0f) ? span / (float)(info->steps - 1) : 0.0f;
        t->enc_init[e] = 0;
    }
    t->c_label[index][0] = t->c_value[index][0] = t->c_unit[index][0] = 0;
    t->led_dirty = 1;
    /* Rien ne part d'ici (fil du host, concurrent de ses propres ecritures
       serie - lecon MFX BUILD8) : run() enverra les barres au prochain tour. */
    t->ind_sent = 0;
    t->addr_dirty = 1;
    t->sel_bar_shown = -1.0f;
}

static void hmi_unaddressed(LV2_Handle h, uint32_t index)
{
    Trio* t = (Trio*)h;
    if (index >= (uint32_t)P_COUNT) return;
    t->w[index].used = 0; t->w[index].addr = NULL; t->w[index].caps = 0;
}


/* ---------------- etat : les favoris voyagent avec la pedalboard ----------------
   Un bloc binaire : « TRF5 » (BUILD34, 16 sons ; TRF1 a TRF4 sont relus), puis par case 8 octets d'en-tete et la grille
   en bits (17 sons x 384 pas = 816 octets). Environ 6,6 Ko en tout.
   Il n'est ecrit que quand on SAUVE la pedalboard dans MOD. */
#define FAV_ROW_BYTES (MAX_STEPS / 8)
#define FAV_BYTES (8 + NSND * FAV_ROW_BYTES)
#define STATE_BYTES (4 + NFAV * FAV_BYTES)
/* formats anciens : 17 sons (BUILD28-29), 18 sons (BUILD30-31) */
#define FAVN_BYTES(r) (8 + (r) * FAV_ROW_BYTES)
#define STATEN_BYTES(r) (4 + NFAV * FAVN_BYTES(r))

/* BUILD34 : les favoris d'avant (21 sons au plus, ancien ordre) sont relus
   dans le nouveau kit. Les sons retires (HAT OPEN, RIDE, TOMS) disparaissent ;
   les roles remplaces suivent leur remplacant, comme dans les styles. */
static const int8_t OLD_TO_KIT[21] = {
     0,  2,  3,  4,  5,   /* KICK, STOMP, SNARE, RIM, CLAVE->SIDESTK */
     1,  8,  9,  7, 12,   /* CAJON->KICK AC, CONGA->TAMB 2, SHAKER->MARACA, TAMBOUR, COWBELL */
    10, -1, 13, -1, 14,   /* HAT, hat ouvert, CRASH, ride, CLAP */
    -1, -1, 15,  6,  1,   /* toms, DOIGTS, SLAP, KICK AC */
    11                    /* HATLOFI */
};

static void fav_pack(const Trio* t, uint8_t* out)
{
    int f, i, k;
    memcpy(out, "TRF5", 4);
    for (f = 0; f < NFAV; f++) {
        uint8_t* p = out + 4 + f * FAV_BYTES;
        float tp = t->fav[f].tempo;
        memset(p, 0, FAV_BYTES);
        p[0] = t->fav[f].used; p[1] = t->fav[f].num; p[2] = t->fav[f].den; p[3] = t->fav[f].bars;
        memcpy(p + 4, &tp, 4);
        for (i = 0; i < NSND; i++)
            for (k = 0; k < MAX_STEPS; k++)
                if (t->fav[f].pat[i][k]) p[8 + i * FAV_ROW_BYTES + k / 8] |= (uint8_t)(1u << (k & 7));
    }
}

/* refuse tout bloc qui ne ressemble pas a ce qu'on ecrit : un etat abime
   ne doit jamais donner une grille absurde */
static int fav_unpack(Trio* t, const uint8_t* in, uint32_t size)
{
    int f, i, k, rows, fb;
    const int8_t* map = NULL;
    if (size == STATE_BYTES && memcmp(in, "TRF5", 4) == 0) { rows = NSND; fb = FAV_BYTES; }
    else if (size == STATEN_BYTES(21) && memcmp(in, "TRF4", 4) == 0) { rows = 21; fb = FAVN_BYTES(21); }  /* BUILD33 */
    else if (size == STATEN_BYTES(19) && memcmp(in, "TRF3", 4) == 0) { rows = 19; fb = FAVN_BYTES(19); }  /* BUILD32 */
    else if (size == STATEN_BYTES(18) && memcmp(in, "TRF2", 4) == 0) { rows = 18; fb = FAVN_BYTES(18); }  /* BUILD30-31 */
    else if (size == STATEN_BYTES(17) && memcmp(in, "TRF1", 4) == 0) { rows = 17; fb = FAVN_BYTES(17); }  /* BUILD28-29 */
    else return 0;
    if (rows != NSND || memcmp(in, "TRF5", 4) != 0) map = OLD_TO_KIT;
    for (f = 0; f < NFAV; f++) {
        const uint8_t* p = in + 4 + f * fb;
        if (p[0] > 1) return 0;
        if (p[0] && (p[1] < 2 || p[1] > 12 || (p[2] != 4 && p[2] != 8) || p[3] < 1 || p[3] > MAX_BARS)) return 0;
    }
    for (f = 0; f < NFAV; f++) {
        const uint8_t* p = in + 4 + f * fb;
        float tp;
        memcpy(&tp, p + 4, 4);
        t->fav[f].used = p[0]; t->fav[f].num = p[1]; t->fav[f].den = p[2]; t->fav[f].bars = p[3];
        t->fav[f].tempo = tp;
        memset(t->fav[f].pat, 0, sizeof(t->fav[f].pat));
        for (i = 0; i < rows; i++) {
            int d = map ? map[i] : i;       /* l'ancien son va dans sa nouvelle case */
            if (d < 0 || d >= NSND) continue;
            for (k = 0; k < MAX_STEPS; k++)
                t->fav[f].pat[d][k] |= (p[8 + i * FAV_ROW_BYTES + k / 8] >> (k & 7)) & 1;
        }
    }
    return 1;
}

#define PAIR_BYTES 6
static LV2_State_Status state_save(LV2_Handle h, LV2_State_Store_Function store,
                                   LV2_State_Handle sh, uint32_t flags,
                                   const LV2_Feature* const* features)
{
    Trio* t = (Trio*)h;
    uint8_t* buf;
    LV2_State_Status st;
    (void)flags; (void)features;
    if (!t->map) return LV2_STATE_ERR_NO_FEATURE;
    buf = (uint8_t*)malloc(STATE_BYTES);         /* hors temps reel : permis */
    if (!buf) return LV2_STATE_ERR_UNKNOWN;
    fav_pack(t, buf);
    st = store(sh, t->urid_favs, buf, STATE_BYTES, t->urid_chunk,
               LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
    free(buf);
    if (st != LV2_STATE_SUCCESS) return st;
    /* BUILD49 : the locked pair of PERCU goes with the pedalboard, in a
       property of its own - build 47 does not know it and leaves it alone */
    if (t->lock) {
        const uint8_t pair[PAIR_BYTES] = { 'T', 'R', 'P', '1', (uint8_t)t->lock_l, (uint8_t)t->lock_r };
        st = store(sh, t->urid_pair, pair, PAIR_BYTES, t->urid_chunk,
                   LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
    }
    return st;
}

static LV2_State_Status state_restore(LV2_Handle h, LV2_State_Retrieve_Function retrieve,
                                      LV2_State_Handle sh, uint32_t flags,
                                      const LV2_Feature* const* features)
{
    Trio* t = (Trio*)h;
    size_t size = 0; uint32_t type = 0, fl = 0;
    const void* data;
    (void)flags; (void)features;
    if (!t->map) return LV2_STATE_ERR_NO_FEATURE;
    /* the locked pair, when the pedalboard has one ; none otherwise */
    {
        const uint8_t* p = (const uint8_t*)retrieve(sh, t->urid_pair, &size, &type, &fl);
        const int ok = p && type == t->urid_chunk && size == PAIR_BYTES && !memcmp(p, "TRP1", 4)
                       && p[4] < NSND && p[5] < NSND && p[4] != p[5];
        if (ok) { t->lock_l = p[4]; t->lock_r = p[5]; }
        t->lock = ok;
    }
    data = retrieve(sh, t->urid_favs, &size, &type, &fl);
    if (!data) return LV2_STATE_SUCCESS;        /* pedalboard d'avant BUILD28 : aucun favori */
    if (type != t->urid_chunk || !fav_unpack(t, (const uint8_t*)data, (uint32_t)size))
        return LV2_STATE_ERR_BAD_TYPE;
    return LV2_STATE_SUCCESS;
}

static const LV2_State_Interface state_iface = { state_save, state_restore };

static const LV2_HMI_PluginNotification hmi_notif = { hmi_addressed, hmi_unaddressed };

/* le widget plein ecran : fil non temps reel, on ne fait que publier */
static void widget_shown(LV2_Handle h, const char* symbol, ALABS_HMI_Widget w,
                         const ALABS_HMI_WidgetArea* area)
{
    Trio* t = (Trio*)h;
    if (!symbol || strcmp(symbol, TS_SYMBOL) != 0) return;
    ts_shown(&t->scr, w, area);
}
static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget w)
{
    Trio* t = (Trio*)h;
    ts_hidden(&t->scr, w);
}
static const ALABS_HMI_WidgetNotification widget_notif = {
    sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden
};

static const void* extension_data(const char* uri)
{
    if (strcmp(uri, LV2_HMI__PluginNotification) == 0) return &hmi_notif;
    if (strcmp(uri, LV2_STATE__interface) == 0) return &state_iface;
    if (strcmp(uri, ALABS_HMI__WidgetNotification) == 0) return &widget_notif;
    return NULL;
}

static const LV2_Descriptor descriptor = {
    TRIO_URI, instantiate, connect_port, activate, run, deactivate, cleanup, extension_data
};

LV2_SYMBOL_EXPORT const LV2_Descriptor* lv2_descriptor(uint32_t i)
{
    return i == 0 ? &descriptor : NULL;
}

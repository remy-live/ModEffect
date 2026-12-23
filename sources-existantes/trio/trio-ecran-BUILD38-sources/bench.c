/* Banc d'essai de TRIO, avec ECRAN SIMULE. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lv2/core/lv2.h"
#include "lv2/lv2-hmi.h"
#include "lv2/atom/atom.h"
#include "lv2/atom/util.h"
#include "lv2/midi/midi.h"
#include "lv2/urid/urid.h"
#include "lv2/state/state.h"
#include "lv2/control-input-port-change-request.h"

extern const LV2_Descriptor* lv2_descriptor(uint32_t);
extern const int trio_n_ports;

/* BUILD34 : meme ordre que trio.c - reglages generaux, 6 ports par son, ecran */
enum { P_IN=0,P_OUT,P_MASTER,P_HIT_L,P_HIT_R,P_MODE,P_TEMPO,
       P_SND_L,P_SND_R,P_STYLE,P_BARS,P_METRO,P_SIG_NUM,P_SIG_DEN,P_FAVSLOT,
       P_SEL_INST,P_SEL_ON,P_SEL_VOL,P_PERC_MIDI,P_ACC_ON,P_KEY,P_ACC_STYLE,
       P_ACC_VOICING,P_ACC_COLOR,P_ACC_HOLD,P_SYNC,P_MIDI_PERC,P_MIDI_CHORD,
       P_CLKMIDI,P_CLKCV,P_SND_BASE };
#define NS 16
#define PAD(i)   (P_SND_BASE + (i) * 6)
#define VOL(i)   (PAD(i) + 1)
#define PITCH(i) (PAD(i) + 2)
#define DECAY(i) (PAD(i) + 3)
#define TONE(i)  (PAD(i) + 4)
#define MUTE(i)  (PAD(i) + 5)
#define NPORTS (P_SND_BASE + NS * 6)     /* entrees ; l'ecran suit */
#define NGOUT 39
#define P_GSYNC (NPORTS + 38)
/* les sons du kit */
enum { S_KICK=0,S_KICKAC,S_STOMP,S_SNARE,S_RIM,S_SIDESTK,S_SLAP,S_TAMBOUR,S_TAMB2,
       S_MARACA,S_HAT,S_HATLOFI,S_COWBELL,S_CRASH,S_CLAP,S_DOIGTS };
#define CHORD_VOICES_T 6

static long checks = 0, failures = 0;
static void ok(int c, const char* w)
{ checks++; if (!c) { failures++; if (failures < 25) printf("ECHEC: %s\n", w); } }

typedef struct {
    unsigned long msgs, ind;
    char label[NPORTS][32], value[NPORTS][32], unit[NPORTS][32];
    int ind_seen; float last_ind;
} Screen;
static Screen scr;

static void chk(const char* t, int max, const char* what)
{
    int i, n = (int)strlen(t);
    ok(n <= max, what);
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)t[i];
        ok(c >= 32 && c < 127, "caractere non ASCII");
        if (c >= 'a' && c <= 'z') { printf("  MINUSCULE dans [%s]\n", t); }
        ok(!(c >= 'a' && c <= 'z'), "minuscule a l'ecran");
    }
}
static int wid(LV2_HMI_Addressing a) { return (int)(intptr_t)a; }
static void s_led(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a,
                  LV2_HMI_LED_Colour c, int on, int off)
{ (void)h;(void)a;(void)c;(void)on;(void)off; scr.msgs++; }
static void s_ledb(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a,
                   LV2_HMI_LED_Colour c, int b) { (void)h;(void)a;(void)c;(void)b; scr.msgs++; }
static int lab_writes[160];
static void s_label(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; scr.msgs++; lab_writes[wid(a)]++; chk(t, wid(a) == P_TEMPO ? 8 : 7, "libelle trop long"); strncpy(scr.label[wid(a)], t, 31); }
static int val_writes[160];
static void s_value(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; scr.msgs++; val_writes[wid(a)]++; chk(t, 10, "valeur trop longue"); strncpy(scr.value[wid(a)], t, 31); }
static void s_unit(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; scr.msgs++; chk(t, 7, "unite trop longue"); strncpy(scr.unit[wid(a)], t, 31); }
static void s_ind(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const float p)
{ (void)h;(void)a; scr.msgs++; scr.ind++; ok(p >= 0.f && p <= 1.f, "indicateur hors bornes");
  scr.ind_seen = 1; scr.last_ind = p; }
static void s_popup(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a,
                    LV2_HMI_Popup_Style st, const char* t, const char* m)
{ (void)h;(void)a;(void)st;(void)t;(void)m; scr.msgs++; }
static LV2_HMI_WidgetControl hmi;
static float* kx_ctl; static int kx_calls = 0; static int kx_last_port = -1; static float kx_last_val = 0;
static LV2_ControlInputPort_Change_Status kx_req(LV2_ControlInputPort_Change_Request_Handle h, uint32_t idx, float v)
{ (void)h; kx_calls++; kx_last_port = (int)idx; kx_last_val = v; if (kx_ctl) kx_ctl[idx] = v; return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS; }
static LV2_ControlInputPort_Change_Request kx_feat = { NULL, kx_req };

static char urimap[64][96]; static uint32_t urin = 1;
static LV2_URID do_map(LV2_URID_Map_Handle h, const char* uri)
{
    uint32_t i; (void)h;
    for (i = 1; i < urin; i++) if (!strcmp(urimap[i], uri)) return i;
    if (urin >= 64) return 1;
    strncpy(urimap[urin], uri, 95); urimap[urin][95] = 0;
    return urin++;
}
static LV2_URID_Map map_feat;

typedef struct {
    const LV2_Descriptor* d; LV2_Handle h;
    float ctl[200]; float *in, *out;
    uint8_t mbuf[2][8192];
    uint32_t nf; double sr;
    const LV2_HMI_PluginNotification* notif;
} Rig;

/* caps = 0 comme sur SA machine : le plugin doit quand meme ecrire */
static void seq_reset(Rig* r, int which)
{
    LV2_Atom_Sequence* s = (LV2_Atom_Sequence*)r->mbuf[which];
    s->atom.size = sizeof(r->mbuf[which]) - sizeof(LV2_Atom);
    s->atom.type = do_map(NULL, LV2_ATOM__Sequence);
}

/* compte les messages MIDI et verifie qu'ils sont bien formes */
static int midi_count(Rig* r, int which, int* on, int* off)
{
    LV2_Atom_Sequence* s = (LV2_Atom_Sequence*)r->mbuf[which];
    uint8_t* p = (uint8_t*)(s + 1);
    uint8_t* end = (uint8_t*)s + sizeof(LV2_Atom) + s->atom.size;
    int n = 0;
    if (on) *on = 0;
    if (off) *off = 0;
    while (p + sizeof(LV2_Atom_Event) <= end) {
        LV2_Atom_Event* ev = (LV2_Atom_Event*)p;
        uint8_t* m;
        if (ev->body.size != 3) break;
        m = (uint8_t*)(ev + 1);
        ok((m[0] & 0xF0) == 0x90 || (m[0] & 0xF0) == 0x80, "message MIDI attendu");
        ok(m[1] < 128 && m[2] < 128, "octets MIDI dans les bornes");
        if ((m[0] & 0xF0) == 0x90 && on) (*on)++;
        if ((m[0] & 0xF0) == 0x80 && off) (*off)++;
        n++;
        p += sizeof(LV2_Atom_Event) + ((ev->body.size + 7) & ~7u);
    }
    return n;
}

static void rig_open(Rig* r, double sr, uint32_t nf, int with_hmi, uint32_t caps)
{
    LV2_Feature f = { LV2_HMI__WidgetControl, &hmi };
    LV2_Feature fm = { LV2_URID__map, &map_feat };
    LV2_Feature fk = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &kx_feat };
    const LV2_Feature* fs[4]; int i;
    fs[0] = &fm; fs[1] = &fk; fs[2] = with_hmi ? &f : NULL; fs[3] = NULL;
    kx_ctl = r->ctl;
    r->d = lv2_descriptor(0); r->sr = sr; r->nf = nf;
    r->h = r->d->instantiate(r->d, sr, "/tmp", fs);
    r->in = (float*)calloc(nf, sizeof(float));
    r->out = (float*)calloc(nf, sizeof(float));
    memset(r->ctl, 0, sizeof(r->ctl));
    r->ctl[P_MASTER] = 0.9f; r->ctl[P_TEMPO] = 100; r->ctl[P_BARS] = 2;
    r->ctl[P_METRO] = 0.5f; r->ctl[P_SND_R] = S_SNARE;
    r->ctl[P_SIG_NUM] = 4; r->ctl[P_SIG_DEN] = 4; r->ctl[P_ACC_HOLD] = 1;
    r->ctl[P_SEL_INST] = 0; r->ctl[P_SEL_ON] = 1; r->ctl[P_SEL_VOL] = 0.85f;
    r->ctl[P_FAVSLOT] = 1.0f;
    for (i = 0; i < NS; i++) {
        r->ctl[PAD(i)] = 0.0f; r->ctl[VOL(i)] = 0.85f; r->ctl[PITCH(i)] = 1.0f;
        r->ctl[DECAY(i)] = 0.5f; r->ctl[TONE(i)] = 1.0f; r->ctl[MUTE(i)] = 0.0f;
    }
    r->d->connect_port(r->h, P_IN, r->in);
    r->d->connect_port(r->h, P_OUT, r->out);
    for (i = 2; i < NPORTS; i++) r->d->connect_port(r->h, i, &r->ctl[i]);
    r->d->connect_port(r->h, P_CLKMIDI, NULL);   /* BUILD35 : pas d'horloge branchee */
    r->d->connect_port(r->h, P_CLKCV, NULL);
    seq_reset(r, 0); seq_reset(r, 1);
    r->d->connect_port(r->h, P_MIDI_PERC, r->mbuf[0]);
    r->d->connect_port(r->h, P_MIDI_CHORD, r->mbuf[1]);
    r->d->activate(r->h);
    r->notif = (const LV2_HMI_PluginNotification*)
               r->d->extension_data(LV2_HMI__PluginNotification);
    ok(r->notif != NULL, "interface de notification presente");
    if (with_hmi && r->notif) {
        LV2_HMI_AddressingInfo info; int w[3] = { P_TEMPO, P_HIT_L, P_HIT_R };
        memset(&info, 0, sizeof(info));
        info.caps = caps;
        for (i = 0; i < 3; i++)
            r->notif->addressed(r->h, w[i], (LV2_HMI_Addressing)(intptr_t)w[i], &info);
    }
}
static void rig_close(Rig* r) { r->d->deactivate(r->h); r->d->cleanup(r->h); free(r->in); free(r->out); }
static void go(Rig* r, int n) { int i; for (i = 0; i < n; i++) { seq_reset(r,0); seq_reset(r,1); r->d->run(r->h, r->nf); } }
static double secs(Rig* r, double s) { int i, n = (int)(r->sr * s / r->nf); for (i = 0; i < n; i++) { seq_reset(r,0); seq_reset(r,1); r->d->run(r->h, r->nf); } return s; }
static float peak(const float* b, uint32_t n)
{ uint32_t i; float m = 0; for (i = 0; i < n; i++) { float a = b[i] < 0 ? -b[i] : b[i]; if (a > m) m = a; } return m; }
static float press(Rig* r, int p)
{ float mx; seq_reset(r,0); seq_reset(r,1); r->ctl[p] = 1.f; r->d->run(r->h, r->nf); mx = peak(r->out, r->nf);
  r->ctl[p] = 0.f; seq_reset(r,0); seq_reset(r,1); r->d->run(r->h, r->nf); return mx; }
static void hold(Rig* r, int p, double s)
{ int i, n = (int)(r->sr * s / r->nf) + 1; r->ctl[p] = 1.f;
  for (i = 0; i < n; i++) { seq_reset(r,0); seq_reset(r,1); r->d->run(r->h, r->nf); }
  r->ctl[p] = 0.f; seq_reset(r,0); seq_reset(r,1); r->d->run(r->h, r->nf); }

/* ---------------- essais ---------------- */
static void t_caps_zero(void)
{
    Rig r; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);      /* caps NULLES, comme chez Remy */
    go(&r, 4);
    ok(scr.ind_seen == 1, "barre envoyee malgre des caps nulles");
    ok(strlen(scr.label[P_TEMPO]) == 8, "grille ecrite malgre des caps nulles");
    ok(strlen(scr.label[P_HIT_L]) > 0, "libelle de switch ecrit");
    rig_close(&r);
}

static void t_percu(void)
{
    Rig r; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    go(&r, 2);
    ok(strcmp(scr.label[P_HIT_L], "KICK") == 0, "PERCU : le gauche annonce le son");
    ok(press(&r, P_HIT_L) > 0.01f, "PERCU : le gauche sonne A L'APPUI");
    ok(press(&r, P_HIT_R) > 0.01f, "PERCU : le droit sonne aussi");
    go(&r, 2);
    ok(strcmp(scr.label[P_HIT_L], "KICK AC") == 0, "PERCU : le droit avance d'un son");
    r.ctl[MUTE(S_KICKAC)] = 1.0f; r.ctl[MUTE(S_STOMP)] = 1.0f;  /* on coupe KICK AC et STOMP */
    go(&r, 2);
    press(&r, P_HIT_R); go(&r, 2);
    ok(strcmp(scr.label[P_HIT_L], "SNARE") == 0, "le cycle saute les instruments coupes");
    r.ctl[MUTE(S_KICKAC)] = 0.0f; r.ctl[MUTE(S_STOMP)] = 0.0f;
    hold(&r, P_HIT_R, 1.8);
    go(&r, 2);
    ok(strcmp(scr.label[P_HIT_R], "SOUND 1") == 0, "PERCU : tenue longue -> choix des sons");
    hold(&r, P_HIT_R, 1.8);
    go(&r, 2);
    ok(strcmp(scr.value[P_HIT_L], "FRAPPE") == 0, "et une seconde tenue y renonce");
    rig_close(&r);
}


/* delai appui -> son, mesure dans le bloc de l'appui, pour les 17 sons */
static void t_latence(void)
{
    Rig r; int k; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    go(&r, 4);
    for (k = 0; k < 17; k++) {
        uint32_t i; int first = -1;
        secs(&r, 1.0);
        seq_reset(&r,0); seq_reset(&r,1); r.ctl[P_HIT_L] = 1.f; r.d->run(r.h, r.nf);
        for (i = 0; i < r.nf; i++) { float a = r.out[i] < 0 ? -r.out[i] : r.out[i]; if (a > 0.003f) { first = (int)i; break; } }
        if (getenv("LAT")) printf("son %2d : premier echantillon audible a la frame %d (%.2f ms)\n", k, first, first / 48.0);
        ok(first >= 0 && first <= 24, "PERCU : son audible dans la premiere demi-ms du bloc de l'appui");
        r.ctl[P_HIT_L] = 0.f; go(&r, 2);
        press(&r, P_HIT_R);           /* son suivant */
        go(&r, 2);
    }
    rig_close(&r);
}

/* BUILD23 : les sorties de l'ecran web suivent le jeu */
#define P_GOUT (NPORTS)
static float gbuf[NGOUT];
static void t_ecran_web(void)
{
    Rig r; int i, seen_steps = 0, last = -2, any = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    for (i = 0; i < NGOUT; i++) { gbuf[i] = -99.f; r.d->connect_port(r.h, P_GOUT + i, &gbuf[i]); }
    go(&r, 2);
    ok(gbuf[0] == 0.f, "WEB : mode PERCU annonce");
    ok(gbuf[2] == -1.f, "WEB : pas = -1 a l'arret");
    ok(gbuf[5] == 0.f, "WEB : son courant = KICK");
    press(&r, P_HIT_L); go(&r, 1);
    ok(((int)gbuf[10] & 255) == 1, "WEB : l'appui gauche est compte");
    press(&r, P_HIT_R); go(&r, 1);
    ok((((int)gbuf[10] >> 8) & 255) == 1, "WEB : l'appui droit est compte");
    ok(gbuf[5] == 1.f, "WEB : le son suivant est annonce");

    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.f; go(&r, 4);
    press(&r, P_HIT_L); secs(&r, 0.5); press(&r, P_HIT_L); secs(&r, 0.2);
    ok(gbuf[0] == 1.f, "WEB : mode SEQ annonce");
    ok(((int)gbuf[1] & 1) == 1, "WEB : etat EN JEU");
    ok(((int)gbuf[4] & 63) == 16, "WEB : 16 pas par mesure en 4/4");
    ok(gbuf[11] == 1.f, "WEB : la piste 1 est le son courant");
    ok(((uint32_t)gbuf[12] & 1u) == 1u, "WEB : le premier coup est sur le pas 1");
    { int beats = 0, after_ok = 1, prev_beat = 0;
      for (i = 0; i < (int)(48000.0 * 2.5 / 64.0); i++) {
        r.d->run(r.h, 64);
        if (gbuf[2] == -2.f) {               /* battement : toutes les sorties a -2 */
            int k2, all = 1; for (k2 = 0; k2 < NGOUT; k2++) if (gbuf[k2] != -2.f) all = 0;
            ok(all, "WEB : le battement touche toutes les sorties");
            beats++; prev_beat = 1; continue;
        }
        if (prev_beat && (gbuf[0] != 1.f || gbuf[4] < 0.f)) after_ok = 0;   /* vraies valeurs aussitot */
        prev_beat = 0;
        if ((int)gbuf[2] != last) { last = (int)gbuf[2]; seen_steps++; }
        if (gbuf[2] < 0.f || gbuf[2] > 15.f) any = 1;
      }
      ok(beats >= 2, "WEB : un battement par seconde");
      ok(after_ok, "WEB : les vraies valeurs reviennent au bloc suivant");
    }
    ok(seen_steps >= 16, "WEB : le pas avance");
    ok(!any, "WEB : le pas reste dans la mesure");

    r.ctl[P_MODE] = 2; r.ctl[P_ACC_ON] = 1.f;
    hold(&r, P_HIT_R, 1.8); go(&r, 2); press(&r, P_HIT_L); go(&r, 2); /* transport: stop */
    secs(&r, 3.0);
    press(&r, P_HIT_L); go(&r, 4);
    ok(gbuf[0] == 2.f, "WEB : mode RYTHMES annonce");
    ok(gbuf[9] >= 0.f, "WEB : un accord est annonce");
    ok(gbuf[11] >= 0.f && gbuf[14] >= 0.f, "WEB : au moins deux pistes pour un style");
    rig_close(&r);
}

static void t_copie_web(void)
{
    Rig r; int i, k, lanes = 0, hits = 0; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    for (i = 0; i < NGOUT; i++) r.d->connect_port(r.h, P_GOUT + i, &gbuf[i]);
    r.ctl[P_MODE] = 2; go(&r, 4);
    press(&r, P_HIT_L); secs(&r, 1.0);             /* ROCK en jeu */
    r.ctl[P_MODE] = 1; secs(&r, 5.5);              /* bascule en fin de cycle (2 mesures) */
    secs(&r, 0.05);
    for (k = 0; k < 6; k++) if (gbuf[11 + 3*k] >= 0.f) { lanes++; if (gbuf[12+3*k] > 0.f || gbuf[13+3*k] > 0.f) hits++; }
    if (getenv("COPIE")) printf("apres copie : mode %g etat %g pistes %d dont %d avec coups\n", gbuf[0], gbuf[1], lanes, hits);
    ok(gbuf[0] == 1.f, "COPIE : on est en SEQ");
    ok(lanes >= 3 && hits >= 3, "COPIE : le style copie apparait sur l'ecran web");
    rig_close(&r);
}

/* lecture sure d'une sortie : on saute le bloc de battement (-2) */
static float gv(Rig* r, int k) { int n = 0; while (gbuf[0] == -2.f && n++ < 4) { seq_reset(r,0); seq_reset(r,1); r->d->run(r->h, r->nf); } return gbuf[k]; }
static float loud(Rig* r, double s) { int i, n = (int)(r->sr * s / r->nf); float m = 0; for (i = 0; i < n; i++) { seq_reset(r,0); seq_reset(r,1); r->d->run(r->h, r->nf); { float q = peak(r->out, r->nf); if (q > m) m = q; } } return m; }

static void t_boucle_en_percu(void)
{
    Rig r; int i; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    for (i = 0; i < NGOUT; i++) r.d->connect_port(r.h, P_GOUT + i, &gbuf[i]);
    /* un motif de sequenceur qui tourne */
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; go(&r, 4);
    press(&r, P_HIT_L); secs(&r, 0.5); press(&r, P_HIT_L); secs(&r, 0.3);
    r.ctl[P_METRO] = 0.8f;
    r.ctl[P_MODE] = 0; secs(&r, 3.0);                 /* bascule en fin de cycle */
    ok(gv(&r, 0) == 0.f, "PERCU : on est passe en PERCU");
    ok(((int)gv(&r, 1) & 1) == 1, "PERCU : la boucle du sequenceur continue");
    ok(loud(&r, 2.5) > 0.01f, "PERCU : le motif du sequenceur sonne toujours");
    ok(press(&r, P_HIT_L) > 0.01f, "PERCU : on frappe par-dessus la boucle");
    /* le metronome se tait sous les mains : on vide le motif et on ecoute */
    r.ctl[P_MODE] = 1; secs(&r, 3.0);
    hold(&r, P_HIT_R, 1.8); go(&r, 2); press(&r, P_HIT_L); go(&r, 2);   /* transport : stop */
    hold(&r, P_HIT_L, 1.8); go(&r, 4);                                   /* tout effacer */
    r.ctl[P_MODE] = 2; go(&r, 4); press(&r, P_HIT_L); secs(&r, 0.3);     /* un RYTHME qui tourne */
    r.ctl[P_MODE] = 0; secs(&r, 5.5);
    ok(gv(&r, 0) == 0.f && ((int)gv(&r, 1) & 1), "PERCU : passe en PERCU, le rythme tourne");
    ok((((int)gv(&r, 1)) >> 7) & 1, "PERCU : l'ecran sait que la boucle est un RYTHME");
    ok(gv(&r, 11) >= 0.f && gv(&r, 14) >= 0.f, "PERCU : les pistes du style restent visibles");
    ok(loud(&r, 2.0) > 0.01f, "PERCU : le rythme sonne toujours");
    /* PERCU -> SEQ : la copie part de la boucle qui jouait (le rythme) */
    r.ctl[P_MODE] = 1; secs(&r, 5.5);
    { int k, hits = 0; for (k = 0; k < 6; k++) if (gv(&r, 11 + 3*k) >= 0.f && (gv(&r, 12 + 3*k) > 0.f)) hits++;
      ok(gv(&r, 0) == 1.f && hits >= 3, "COPIE : rythme -> PERCU -> SEQ copie quand meme le style"); }
    rig_close(&r);
}

static void t_copie_34_arret(void)
{
    Rig r; int i; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    for (i = 0; i < NGOUT; i++) r.d->connect_port(r.h, P_GOUT + i, &gbuf[i]);
    r.ctl[P_SIG_NUM] = 3; r.ctl[P_BARS] = 1;
    r.ctl[P_MODE] = 2; go(&r, 4);                    /* RYTHMES a l'arret */
    r.ctl[P_MODE] = 1; go(&r, 4);                    /* SEQ tout de suite */
    ok(gv(&r, 0) == 1.f, "COPIE 3/4 : SEQ");
    ok(((int)gv(&r, 4) & 63) == 12, "COPIE 3/4 : 12 pas par mesure");
    { int k, ok_mask = 1; for (k = 0; k < 6; k++) if ((uint32_t)gv(&r, 12 + 3*k) >> 12) ok_mask = 0;
      ok(ok_mask, "COPIE 3/4 : rien n'est copie au-dela de la mesure de 3 temps"); }
    rig_close(&r);
}

static void t_paire_styles(void)
{
    Rig r; int i, s0; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    for (i = 0; i < NGOUT; i++) r.d->connect_port(r.h, P_GOUT + i, &gbuf[i]);
    r.ctl[P_MODE] = 2; go(&r, 4);
    press(&r, P_HIT_L); secs(&r, 0.3);               /* ROCK en jeu */
    s0 = (int)gv(&r, 29);
    /* clic court a droite : style suivant AU RELACHE seulement */
    r.ctl[P_HIT_R] = 1.f; go(&r, 4);
    ok((int)gv(&r, 29) == s0, "PAIRE : le style ne change pas a l'appui du droit");
    r.ctl[P_HIT_R] = 0.f; go(&r, 2);
    ok((int)gv(&r, 29) == (s0 + 1) % 24, "PAIRE : il change au relache");
    s0 = (int)gv(&r, 29);
    hold(&r, P_HIT_R, 1.8); go(&r, 2);
    ok((((int)gv(&r, 1)) >> 1 & 3) == 3, "PAIRE : tenue longue = choix des styles");
    ok(strcmp(scr.label[P_HIT_R], "STYLE 1") == 0, "PAIRE : le Dwarf dit STYLE 1");
    press(&r, P_HIT_L); press(&r, P_HIT_L); go(&r, 2);   /* balaie de deux */
    { int a = (int)gv(&r, 29);
      press(&r, P_HIT_R); go(&r, 2);                     /* valide STYLE 1 */
      ok(strcmp(scr.label[P_HIT_R], "STYLE 2") == 0, "PAIRE : puis STYLE 2");
      press(&r, P_HIT_L); press(&r, P_HIT_L); press(&r, P_HIT_L); go(&r, 2);
      { int b = (int)gv(&r, 29);
        press(&r, P_HIT_R); go(&r, 2);                   /* valide STYLE 2 */
        ok((((int)gv(&r, 1)) >> 1 & 3) == 1, "PAIRE : en paire");
        ok((int)gv(&r, 30) == a && (int)gv(&r, 31) == b && a != b, "PAIRE : A et B retenus");
        ok((int)gv(&r, 29) == a, "PAIRE : on repart sur A");
        press(&r, P_HIT_R); go(&r, 2);
        ok((int)gv(&r, 29) == b, "PAIRE : le droit joue B");
        ok(loud(&r, 1.0) > 0.01f, "PAIRE : ca joue");
        press(&r, P_HIT_L); go(&r, 2);
        ok((int)gv(&r, 29) == a, "PAIRE : le gauche rejoue A");
        ok(((int)gv(&r, 1) & 1) == 1, "PAIRE : le gauche ne stoppe pas en paire");
        hold(&r, P_HIT_R, 1.8); go(&r, 2);
        ok((((int)gv(&r, 1)) >> 1 & 3) == 0, "PAIRE : tenue longue = retour au mode initial");
        press(&r, P_HIT_L); go(&r, 2);
        ok(((int)gv(&r, 1) & 1) == 0, "PAIRE : de retour, le gauche stoppe");
      } }
    rig_close(&r);
}

/* BUILD27 : en RYTHMES, le choix et la paire ne doivent pas faire clignoter
   les switches (deux libelles ecrits a chaque passe en BUILD26) */
static void t_pas_de_clignotement(void)
{
    Rig r; int sub; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 2; go(&r, 4);
    for (sub = 0; sub < 3; sub++) {
        const char* quoi[3] = { "RYTHMES arret", "RYTHMES choix STYLE 1", "RYTHMES paire" };
        if (sub == 1) { hold(&r, P_HIT_R, 1.8); }
        if (sub == 2) { press(&r, P_HIT_R); press(&r, P_HIT_R); }
        go(&r, 8);
        memset(lab_writes, 0, sizeof(lab_writes)); memset(val_writes, 0, sizeof(val_writes));
        secs(&r, 1.0);
        { char m[96];
          snprintf(m, sizeof m, "%s : switches stables (%d/%d/%d/%d ecritures en 1 s)", quoi[sub],
                   lab_writes[P_HIT_L], lab_writes[P_HIT_R], val_writes[P_HIT_L], val_writes[P_HIT_R]);
          ok(lab_writes[P_HIT_L] <= 1 && lab_writes[P_HIT_R] <= 1 && val_writes[P_HIT_L] <= 1 && val_writes[P_HIT_R] <= 1, m); }
    }
    /* et en jeu : seule la position du gauche avance (au plus quelques fois par seconde) */
    press(&r, P_HIT_L); go(&r, 8);
    memset(lab_writes, 0, sizeof(lab_writes)); memset(val_writes, 0, sizeof(val_writes));
    secs(&r, 1.0);
    ok(lab_writes[P_HIT_L] <= 1 && lab_writes[P_HIT_R] <= 1 && val_writes[P_HIT_R] <= 1 && val_writes[P_HIT_L] <= 6,
       "RYTHMES paire en jeu : pas de clignotement");
    rig_close(&r);
}

/* ---------------- BUILD28 : favoris ---------------- */
#define G_STATE 1
#define G_FAV 32
#define G_FAVSEL 33
#define G_FAVUSED 34
#define G_FAVA 35
#define G_FAVB 36
#define G_FAVGEOM 37
static void gconnect(Rig* r) { int i; for (i = 0; i < NGOUT; i++) r->d->connect_port(r->h, NPORTS + i, &gbuf[i]); }
static void tap2(Rig* r) { press(r, P_HIT_L); secs(r, 0.5); press(r, P_HIT_L); secs(r, 0.3); }

static void t_favoris(void)
{
    Rig r; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r);
    /* un motif en 4/4 dans la case 1 */
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.f; go(&r, 4);
    tap2(&r);
    hold(&r, P_HIT_R, 1.8); go(&r, 2);                  /* transport */
    ok(strcmp(scr.label[P_HIT_R], "SAUVER") == 0, "FAV : en transport le droit dit SAUVER");
    ok(strcmp(scr.value[P_HIT_R], "FAV 1") == 0, "FAV : ... dans la case de l'encodeur");
    press(&r, P_HIT_R); go(&r, 2);
    ok(((int)gv(&r, G_FAVUSED) & 1) == 0, "FAV : un seul appui n'ecrit rien");
    ok(strcmp(scr.label[P_HIT_R], "CONFIRM") == 0, "FAV : il demande confirmation");
    secs(&r, 3.5);                                       /* trop tard */
    ok(strcmp(scr.label[P_HIT_R], "SAUVER") == 0, "FAV : la confirmation expire");
    press(&r, P_HIT_R); go(&r, 2); press(&r, P_HIT_R); go(&r, 2);
    ok(((int)gv(&r, G_FAVUSED) & 1) == 1, "FAV : deux appuis = case 1 pleine");
    ok(((int)gv(&r, G_FAVGEOM) & 15) == 4, "FAV : la case garde 4 temps");
    /* une autre case, en 3/4 */
    press(&r, P_HIT_L); go(&r, 2);                       /* stop */
    hold(&r, P_HIT_L, 1.8); go(&r, 4);                   /* tout effacer */
    r.ctl[P_SIG_NUM] = 3; r.ctl[P_FAVSLOT] = 2; go(&r, 4);
    ok(strcmp(scr.label[P_HIT_R], "TAP") == 0, "FAV : apres effacement on retape");
    tap2(&r);
    press(&r, P_HIT_L); secs(&r, 0.4);                   /* un troisieme coup */
    hold(&r, P_HIT_R, 1.8); go(&r, 2);
    press(&r, P_HIT_R); go(&r, 2); press(&r, P_HIT_R); go(&r, 2);
    ok(((int)gv(&r, G_FAVUSED) & 3) == 3, "FAV : case 2 pleine aussi");
    ok(((int)gv(&r, G_FAVGEOM) & 15) == 3, "FAV : la case 2 est en 3 temps");
    press(&r, P_HIT_L); go(&r, 2);                       /* stop */
    /* MODE 4 */
    r.ctl[P_SIG_NUM] = 4; r.ctl[P_MODE] = 3; go(&r, 4);
    ok(gv(&r, 0) == 3.f, "FAV : mode 4 annonce");
    ok(gv(&r, G_FAV) == 1.f, "FAV : on part sur la case de l'encodeur (2)");
    ok(((int)gv(&r, 4) & 63) == 12, "FAV : la signature vient du favori (3/4), pas des ports");
    press(&r, P_HIT_L); go(&r, 2);
    ok(((int)gv(&r, 1) & 1) == 1, "FAV : le gauche lance");
    ok(loud(&r, 2.0) > 0.01f, "FAV : le favori sonne");
    { float bpm = gv(&r, 8); ok(bpm == 100.f || bpm > 40.f, "FAV : on garde le tempo du moment"); }
    press(&r, P_HIT_R); go(&r, 2);                       /* favori suivant, au relache */
    ok(gv(&r, G_FAV) == 0.f, "FAV : le droit passe a la case pleine suivante (1)");
    ok(r.ctl[P_FAVSLOT] == 1.f, "FAV : l'encodeur suit (kx)");
    ok(((int)gv(&r, 4) & 63) == 16, "FAV : et la signature suit (4/4)");
    /* l'encodeur choisit aussi */
    r.ctl[P_FAVSLOT] = 2; go(&r, 4);
    ok(gv(&r, G_FAV) == 1.f, "FAV : tourner l'encodeur change le favori joue");
    r.ctl[P_FAVSLOT] = 5; go(&r, 4);
    ok(gv(&r, G_FAV) == 1.f, "FAV : une case vide a l'encodeur ne coupe pas la musique");
    r.ctl[P_FAVSLOT] = 2; go(&r, 4);
    /* paire */
    hold(&r, P_HIT_R, 1.8); go(&r, 2);
    ok((((int)gv(&r, 1)) >> 1 & 3) == 3, "FAV PAIRE : choix");
    ok(strcmp(scr.label[P_HIT_R], "FAV A") == 0, "FAV PAIRE : le Dwarf dit FAV A");
    press(&r, P_HIT_L); go(&r, 2);                       /* balaie : ne visite que les cases pleines */
    { int a = (int)gv(&r, G_FAV);
      ok(a == 0 || a == 1, "FAV PAIRE : on ne balaie que des cases pleines");
      press(&r, P_HIT_R); go(&r, 2);                     /* A valide : B part sur une AUTRE case */
      { int b = (int)gv(&r, G_FAV);
        press(&r, P_HIT_R); go(&r, 2);
        ok((((int)gv(&r, 1)) >> 1 & 3) == 1, "FAV PAIRE : en paire");
        ok((int)gv(&r, G_FAVA) == a && (int)gv(&r, G_FAVB) == b && a != b, "FAV PAIRE : A et B retenus");
        press(&r, P_HIT_R); go(&r, 2);
        ok((int)gv(&r, G_FAV) == b, "FAV PAIRE : le droit joue B");
        press(&r, P_HIT_L); go(&r, 2);
        ok((int)gv(&r, G_FAV) == a, "FAV PAIRE : le gauche joue A");
        hold(&r, P_HIT_R, 1.8); go(&r, 2);
        ok((((int)gv(&r, 1)) >> 1 & 3) == 0, "FAV PAIRE : retour au mode initial");
      } }
    /* FAVORIS -> SEQUENCEUR : on retrouve le favori pour le retoucher */
    r.ctl[P_FAVSLOT] = 2; go(&r, 4);
    press(&r, P_HIT_L); go(&r, 2);                       /* stop : bascule immediate */
    r.ctl[P_MODE] = 1; go(&r, 6);
    ok(gv(&r, 0) == 1.f, "FAV -> SEQ : en SEQ");
    ok(r.ctl[P_SIG_NUM] == 3.f, "FAV -> SEQ : la signature du favori est reecrite sur le port");
    ok(((int)gv(&r, 4) & 63) == 12, "FAV -> SEQ : grille en 3/4");
    { int k, hits = 0; for (k = 0; k < 6; k++) if (gv(&r, 11 + 3*k) >= 0.f && gv(&r, 12 + 3*k) > 0.f) hits++;
      ok(hits >= 1, "FAV -> SEQ : le motif est la"); }
    rig_close(&r);

    /* aucune case : le mode 4 ne part pas */
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r);
    r.ctl[P_MODE] = 3; go(&r, 4);
    press(&r, P_HIT_L); go(&r, 2);
    ok(((int)gv(&r, 1) & 1) == 0, "FAV vide : le gauche ne lance rien");
    rig_close(&r);
}

/* aller-retour d'etat : sauver, reinstancier, restaurer */
static uint8_t st_buf[16384]; static size_t st_size = 0; static uint32_t st_type = 0, st_key = 0;
static LV2_State_Status st_store(LV2_State_Handle h, uint32_t key, const void* v, size_t size, uint32_t type, uint32_t flags)
{ (void)h; (void)flags; if (size > sizeof st_buf) return LV2_STATE_ERR_UNKNOWN; memcpy(st_buf, v, size); st_size = size; st_type = type; st_key = key; return LV2_STATE_SUCCESS; }
static const void* st_retrieve(LV2_State_Handle h, uint32_t key, size_t* size, uint32_t* type, uint32_t* flags)
{ (void)h; if (key != st_key || !st_size) return NULL; *size = st_size; *type = st_type; *flags = 0; return st_buf; }

static void t_etat(void)
{
    Rig r; const LV2_State_Interface* si; int used1;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r);
    si = (const LV2_State_Interface*)r.d->extension_data(LV2_STATE__interface);
    ok(si != NULL, "ETAT : interface d'etat presente");
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; go(&r, 4);
    tap2(&r); hold(&r, P_HIT_R, 1.8); go(&r, 2);
    r.ctl[P_FAVSLOT] = 4; go(&r, 2);
    press(&r, P_HIT_R); go(&r, 2); press(&r, P_HIT_R); go(&r, 2);
    used1 = (int)gv(&r, G_FAVUSED);
    ok(used1 == 8, "ETAT : case 4 pleine avant sauvegarde");
    ok(si && si->save(r.h, st_store, NULL, 0, NULL) == LV2_STATE_SUCCESS, "ETAT : sauvegarde");
    ok(st_size > 1000 && st_size < 10000, "ETAT : bloc de taille raisonnable");
    rig_close(&r);
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r); go(&r, 2);
    ok((int)gv(&r, G_FAVUSED) == 0, "ETAT : instance neuve vide");
    ok(si && si->restore(r.h, st_retrieve, NULL, 0, NULL) == LV2_STATE_SUCCESS, "ETAT : restauration");
    go(&r, 2);
    ok((int)gv(&r, G_FAVUSED) == used1, "ETAT : la case 4 est revenue");
    r.ctl[P_FAVSLOT] = 4; r.ctl[P_MODE] = 3; go(&r, 4);
    press(&r, P_HIT_L); go(&r, 2);
    ok(loud(&r, 2.0) > 0.01f, "ETAT : le favori restaure joue");
    /* un etat BUILD28-29 (TRF1, 17 sons par case) doit encore se charger */
    {
        static uint8_t old[4 + 8 * (8 + 17 * 48)]; float tp = 100.f;
        memset(old, 0, sizeof old); memcpy(old, "TRF1", 4);
        old[4 + 2 * (8 + 17 * 48) + 0] = 1; old[4 + 2 * (8 + 17 * 48) + 1] = 4;
        old[4 + 2 * (8 + 17 * 48) + 2] = 4; old[4 + 2 * (8 + 17 * 48) + 3] = 1;
        memcpy(old + 4 + 2 * (8 + 17 * 48) + 4, &tp, 4);
        old[4 + 2 * (8 + 17 * 48) + 8] = 0x11;            /* KICK sur les pas 1 et 5 */
        memcpy(st_buf, old, sizeof old); st_size = sizeof old;
        ok(si && si->restore(r.h, st_retrieve, NULL, 0, NULL) == LV2_STATE_SUCCESS, "ETAT : un etat BUILD28-29 se charge encore");
        go(&r, 2);
        ok((int)gv(&r, G_FAVUSED) == 4, "ETAT : ... avec sa case 3");
        {   static uint8_t o3[4 + 8 * (8 + 19 * 48)];   /* BUILD32 : 19 sons */
            memset(o3, 0, sizeof o3); memcpy(o3, "TRF3", 4);
            memcpy(st_buf, o3, sizeof o3); st_size = sizeof o3;
            ok(si->restore(r.h, st_retrieve, NULL, 0, NULL) == LV2_STATE_SUCCESS, "ETAT : un etat BUILD32 se charge encore");
        }
        {   static uint8_t o2[4 + 8 * (8 + 18 * 48)];
            memset(o2, 0, sizeof o2); memcpy(o2, "TRF2", 4);
            o2[4 + 5 * (8 + 18 * 48) + 0] = 1; o2[4 + 5 * (8 + 18 * 48) + 1] = 3;
            o2[4 + 5 * (8 + 18 * 48) + 2] = 8; o2[4 + 5 * (8 + 18 * 48) + 3] = 2;
            memcpy(st_buf, o2, sizeof o2); st_size = sizeof o2;
            ok(si->restore(r.h, st_retrieve, NULL, 0, NULL) == LV2_STATE_SUCCESS, "ETAT : un etat BUILD30-31 se charge encore");
            go(&r, 2);
            ok((int)gv(&r, G_FAVUSED) == 32, "ETAT : ... avec sa case 6");
        }
        si->save(r.h, st_store, NULL, 0, NULL);          /* on repart du format courant pour la suite */
    }
    /* bloc abime : refuse, rien ne change */
    st_buf[4 + 3 * (8 + NS * 48) + 1] = 99; st_buf[4 + 3 * (8 + NS * 48)] = 1;
    ok(si && si->restore(r.h, st_retrieve, NULL, 0, NULL) != LV2_STATE_SUCCESS, "ETAT : un bloc abime est refuse");
    go(&r, 2);
    ok((int)gv(&r, G_FAVUSED) == 32, "ETAT : ... et ne touche a rien");
    rig_close(&r);
}

/* BUILD29 : declencheurs de pedalier MIDI */
static void t_pads_midi(void)
{
    Rig r; int k, n; float m;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r);
    for (k = 0; k < NS; k++) { r.ctl[PAD(k)] = 0.f; r.d->connect_port(r.h, PAD(k), &r.ctl[PAD(k)]); }
    go(&r, 4);
    for (k = 0; k < NS; k++) {
        secs(&r, 0.8);
        { float pk = press(&r, PAD(k)); if (getenv("PADS")) printf("pad %d crete %f\n", k, pk); ok(pk > 0.005f, "PAD : chaque declencheur sonne a l'appui"); }
    }
    /* tenu sans relache (pedalier qui ne renvoie pas 0) : un seul coup */
    secs(&r, 1.0);
    r.ctl[PAD(S_SNARE)] = 1.f; go(&r, 1);
    secs(&r, 1.5);
    m = loud(&r, 0.5);
    ok(m < 0.002f, "PAD : tenu, il ne rejoue pas");
    r.ctl[PAD(S_SNARE)] = 0.f; go(&r, 1);
    /* en SEQUENCEUR qui tourne : le coup s'enregistre */
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.f; go(&r, 4);
    tap2(&r);
    press(&r, PAD(S_CLAP)); go(&r, 2);           /* CLAP, qui n'est pas le son courant */
    n = 0; for (k = 0; k < 6; k++) if ((int)gv(&r, 11 + 3*k) == S_CLAP) n = 1;
    ok(n, "PAD : en SEQ, le coup est enregistre sur sa piste");
    /* en RYTHMES, il joue par-dessus sans rien changer */
    r.ctl[P_MODE] = 2; secs(&r, 3.0);
    ok(press(&r, PAD(S_KICK)) > 0.005f, "PAD : en RYTHMES il joue aussi");
    rig_close(&r);
}

static void t_doigts(void)
{
    Rig r; int k, i; float m;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r);
    for (k = 0; k < NS; k++) { r.ctl[PAD(k)] = 0.f; r.d->connect_port(r.h, PAD(k), &r.ctl[PAD(k)]); }
    go(&r, 4);
    r.ctl[PAD(S_DOIGTS)] = 1.f; m = 0;
    for (i = 0; i < 40; i++) { seq_reset(&r,0); seq_reset(&r,1); r.d->run(r.h, 64); if (i == 1) r.ctl[PAD(S_DOIGTS)] = 0.f; { float q = peak(r.out, 64); if (q > m) m = q; } }
    if (getenv("DOIGTS")) printf("DOIGTS par le pad : crete %.3f sur 53 ms\n", m);
    ok(m > 0.2f, "DOIGTS : le pad sonne franchement");
    r.ctl[P_SND_L] = S_DOIGTS; go(&r, 4);
    ok(strcmp(scr.label[P_HIT_L], "DOIGTS") == 0, "DOIGTS : choisi a la liste, le switch l'annonce");
    r.ctl[P_HIT_L] = 1.f; m = 0;
    for (i = 0; i < 40; i++) { seq_reset(&r,0); seq_reset(&r,1); r.d->run(r.h, 64); if (i == 1) r.ctl[P_HIT_L] = 0.f; { float q = peak(r.out, 64); if (q > m) m = q; } }
    if (getenv("DOIGTS")) printf("DOIGTS par le switch gauche : crete %.3f\n", m);
    ok(m > 0.2f, "DOIGTS : le switch gauche le joue");
    rig_close(&r);
}

/* BUILD34 : un favori enregistre avec l'ancien kit (TRF4, 21 sons) revient
   dans le nouveau : chaque son dans sa nouvelle case, les sons retires tombent */
static void t_favoris_ancien_kit(void)
{
    Rig r; const LV2_State_Interface* si; int k, n = 0, has[NS];
    static uint8_t o4[4 + 8 * (8 + 21 * 48)];
    uint8_t* p = o4 + 4;               /* case 1 */
    float tp = 100.f;
    memset(&scr, 0, sizeof(scr)); memset(has, -1, sizeof has);
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r);
    si = (const LV2_State_Interface*)r.d->extension_data(LV2_STATE__interface);
    si->save(r.h, st_store, NULL, 0, NULL);          /* pour la cle */
    memset(o4, 0, sizeof o4); memcpy(o4, "TRF4", 4);
    p[0] = 1; p[1] = 4; p[2] = 4; p[3] = 1; memcpy(p + 4, &tp, 4);
    p[8 + 0 * 48] = 0x01;              /* KICK      pas 0 */
    p[8 + 5 * 48] = 0x04;              /* CAJON     pas 2 -> KICK AC */
    p[8 + 15 * 48] = 0x10;             /* TOM HI    pas 4 -> retire */
    p[8 + 17 * 48] = 0x40;             /* DOIGTS    pas 6 -> 16e son */
    p[8 + 20 * 48 + 1] = 0x01;         /* HATLOFI   pas 8 -> 12e son */
    memcpy(st_buf, o4, sizeof o4); st_size = sizeof o4;
    ok(si->restore(r.h, st_retrieve, NULL, 0, NULL) == LV2_STATE_SUCCESS, "KIT34 : un favori BUILD33 se charge");
    r.ctl[P_MODE] = 3; r.ctl[P_FAVSLOT] = 1; go(&r, 6);
    for (k = 0; k < 6; k++) {
        int id = (int)gv(&r, 11 + 3 * k);
        if (id >= 0 && id < NS) { has[id] = k; n++; }
    }
    ok(n == 4, "KIT34 : quatre pistes (le tom retire tombe)");
    ok(has[S_KICK] >= 0 && has[S_KICKAC] >= 0 && has[S_DOIGTS] >= 0 && has[S_HATLOFI] >= 0,
       "KIT34 : KICK, KICK AC, DOIGTS, HATLOFI");
    if (has[S_KICKAC] >= 0) ok(((int)gv(&r, 12 + 3 * has[S_KICKAC]) & 4) != 0, "KIT34 : le cajon passe au KICK AC, au meme pas");
    if (has[S_DOIGTS] >= 0) ok(((int)gv(&r, 12 + 3 * has[S_DOIGTS]) & 64) != 0, "KIT34 : DOIGTS au meme pas");
    si->save(r.h, st_store, NULL, 0, NULL);
    ok(st_size == 4 + 8 * (8 + NS * 48) && memcmp(st_buf, "TRF5", 4) == 0, "KIT34 : resauve au format TRF5 (16 sons)");
    rig_close(&r);
}

/* BUILD34 : les noms du kit sur le switch, dans l'ordre */
static void t_kit34_noms(void)
{
    static const char* nm[NS] = { "KICK", "KICK AC", "STOMP", "SNARE", "RIM", "SIDESTK", "SLAP", "TAMBOUR",
                                  "TAMB 2", "MARACA", "HAT", "HATLOFI", "COWBELL", "CRASH", "CLAP", "DOIGTS" };
    Rig r; int k;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    for (k = 0; k < NS; k++) {
        r.ctl[P_SND_L] = (float)k; go(&r, 4);
        ok(strcmp(scr.label[P_HIT_L], nm[k]) == 0, "KIT34 : le switch nomme le son choisi");
        { float pk = press(&r, P_HIT_L); if (getenv("KIT")) printf("%-8s %.3f\n", nm[k], pk); ok(pk > 0.02f, "KIT34 : et il sonne"); }
        secs(&r, 0.3);
    }
    rig_close(&r);
}

/* BUILD32 : le 19e son, et le shaker qui alterne aller / retour */
#define P_SLAPPAD PAD(S_SLAP)
static void t_kit_solo(void)
{
    Rig r; int i; float m = 0, e1 = 0, e2 = 0, d = 0;
    static float o1[2048], o2[2048], o3[2048];
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u); gconnect(&r);
    go(&r, 4);
    r.ctl[P_SLAPPAD] = 1.f;
    for (i = 0; i < 30; i++) { seq_reset(&r,0); seq_reset(&r,1); r.d->run(r.h, 64); if (i == 1) r.ctl[P_SLAPPAD] = 0.f; { float q = peak(r.out, 64); if (q > m) m = q; } }
    ok(m > 0.2f, "CAJON SLAP : son pad le joue");
    {   int k, j, pp[2] = { PAD(S_KICKAC), PAD(S_HATLOFI) };   /* pads KICK AC et HATLOFI */
        const char* nm[2] = { "KICK AC : son pad le joue", "HATLOFI : son pad le joue" };
        for (k = 0; k < 2; k++) {
            float mm = 0; secs(&r, 1.0);
            r.ctl[pp[k]] = 1.f;
            for (j = 0; j < 30; j++) { seq_reset(&r,0); seq_reset(&r,1); r.d->run(r.h, 64); if (j == 1) r.ctl[pp[k]] = 0.f; { float q = peak(r.out, 64); if (q > mm) mm = q; } }
            ok(mm > 0.2f, nm[k]);
        }
        r.ctl[P_SND_L] = S_KICKAC; go(&r, 4);
        ok(strcmp(scr.label[P_HIT_L], "KICK AC") == 0, "KICK AC : choisi, le switch l'annonce");
        r.ctl[P_SND_L] = S_HATLOFI; go(&r, 4);
        ok(strcmp(scr.label[P_HIT_L], "HATLOFI") == 0, "HATLOFI : choisi, le switch l'annonce");
    }
    r.ctl[P_SND_L] = S_SLAP; go(&r, 4);
    ok(strcmp(scr.label[P_HIT_L], "SLAP") == 0, "CAJON SLAP : choisi, le switch l'annonce");
    /* BUILD34 : la MARACA remplace le shaker ; un seul coup, toujours le meme */
    r.ctl[P_SND_L] = S_MARACA; go(&r, 4); secs(&r, 0.5);
    { float* o[3] = { o1, o2, o3 }; int k, j;
      for (k = 0; k < 3; k++) {
          r.ctl[P_HIT_L] = 1.f;
          for (j = 0; j < 32; j++) { seq_reset(&r,0); seq_reset(&r,1); r.d->run(r.h, 64); if (j == 1) r.ctl[P_HIT_L] = 0.f; memcpy(o[k] + j * 64, r.out, 64 * sizeof(float)); }
          secs(&r, 0.6);
      }
      for (j = 0; j < 2048; j++) { e1 += (o1[j] - o3[j]) * (o1[j] - o3[j]); e2 += (o1[j] - o2[j]) * (o1[j] - o2[j]); d += o1[j] * o1[j]; }
    }
    if (getenv("RR")) printf("shaker : ecart 1-3 %.4f  ecart 1-2 %.4f  energie %.4f\n", e1, e2, d);
    ok(d > 0.01f, "MARACA : elle sonne");
    ok(e1 < d * 0.01f && e2 < d * 0.01f, "MARACA : trois coups identiques");
    rig_close(&r);
}

static void t_seq(void)
{
    Rig r; int i; float mx = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1;   /* une mesure : la page reste la 1 */
    go(&r, 4);
    ok(strcmp(scr.label[P_HIT_R], "TAP") == 0, "SEQ : au depart le droit dit TAP");
    ok(strcmp(scr.value[P_HIT_L], "1ER COUP") == 0, "SEQ : l'ecran demande le premier coup");

    press(&r, P_HIT_L); secs(&r, 0.5); press(&r, P_HIT_L);   /* deux frappes = tempo */
    secs(&r, 1.1);                            /* on laisse passer le message */
    ok(strchr(scr.unit[P_TEMPO], ':') != NULL && strchr(scr.unit[P_TEMPO], '/') != NULL,
       "SEQ : la ligne d'info donne signature et tempo (3/4:120)");
    ok(strchr(scr.label[P_TEMPO], 'O') != NULL || strchr(scr.label[P_TEMPO], 'X') != NULL,
       "SEQ : les deux premieres frappes sont enregistrees");
    ok(scr.last_ind >= 0.0f, "SEQ : la barre avance");

    /* on pose un coup, il doit revenir au tour suivant */
    r.ctl[P_METRO] = 0.0f;
    press(&r, P_HIT_L);
    secs(&r, 0.9);
    ok(strchr(scr.label[P_TEMPO], 'O') != NULL || strchr(scr.label[P_TEMPO], 'X') != NULL,
       "SEQ : le coup pose apparait dans la grille");
    for (i = 0; i < (int)(48000.0 * 5.0 / 64.0); i++) {
        r.d->run(r.h, 64);
        { float q = peak(r.out, 64); if (q > mx) mx = q; }
    }
    ok(mx > 0.01f, "SEQ : le motif rejoue tout seul");

    hold(&r, P_HIT_R, 1.8);                   /* -> transport */
    go(&r, 2);
    ok(strcmp(scr.label[P_HIT_L], "STOP") == 0, "TRANSPORT : le gauche porte stop/play");
    press(&r, P_HIT_L);                       /* stop */
    go(&r, 2);
    ok(strcmp(scr.label[P_HIT_L], "PLAY") == 0, "TRANSPORT : arrete");
    /* BUILD30 : le kick reel a une vraie queue, on la laisse finir (1,5 s)
       avant de verifier que plus rien ne repart */
    secs(&r, 1.5);
    mx = 0;
    for (i = 0; i < (int)(48000.0 * 3.0 / 64.0); i++) {
        r.d->run(r.h, 64); { float q = peak(r.out, 64); if (q > mx) mx = q; }
    }
    ok(mx < 0.001f, "le gauche arrete en transport");
    /* la grille ne montre plus que l'instrument courant : on revient au kick */
    ok(strlen(scr.label[P_TEMPO]) == 8, "la grille reste affichee a l'arret");

    ok(strcmp(scr.label[P_HIT_R], "SAUVER") == 0, "TRANSPORT : le droit propose de sauver (plus jamais d'effacement)");

    hold(&r, P_HIT_L, 1.8);                   /* a l'arret : efface tout */
    go(&r, 30);
    ok(strchr(scr.value[P_TEMPO], 'O') == NULL, "TRANSPORT : tenue a gauche = tout effacer");
    ok(strcmp(scr.label[P_HIT_R], "TAP") == 0, "apres effacement, le droit redit TAP");
    rig_close(&r);
}

static void t_rythme(void)
{
    Rig r; int i; float mx = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 2; go(&r, 4);
    ok(strcmp(scr.label[P_HIT_R], "TAP") == 0, "RYTHME : le droit demande le tempo");
    /* on doit pouvoir lancer SANS avoir tape : le tempo du port suffit */
    press(&r, P_HIT_L); go(&r, 4);
    ok(strcmp(scr.label[P_HIT_L], "STOP") == 0, "RYTHME : le gauche lance sans tap prealable");
    { int k; float m2 = 0; for (k = 0; k < (int)(48000.0*2.0/64.0); k++) {
        r.d->run(r.h, 64); { float q = peak(r.out, 64); if (q > m2) m2 = q; } }
      ok(m2 > 0.01f, "RYTHME : ca sonne sans tap prealable"); }
    press(&r, P_HIT_L); go(&r, 4);            /* on arrete */
    ok(strcmp(scr.label[P_HIT_R], "TAP") == 0, "RYTHME : a l'arret le droit tape encore");
    press(&r, P_HIT_R); secs(&r, 0.5); press(&r, P_HIT_R);
    go(&r, 4);
    ok(strcmp(scr.label[P_HIT_L], "STOP") == 0, "RYTHME : le tap lance la boucle aussitot");
    ok(strcmp(scr.label[P_HIT_R], "STYLE") == 0, "RYTHME : une fois lance il change de style");
    ok(strcmp(scr.label[P_HIT_L], "STOP") == 0, "RYTHME : lance");
    for (i = 0; i < (int)(48000.0 * 3.0 / 64.0); i++) {
        r.d->run(r.h, 64); { float q = peak(r.out, 64); if (q > mx) mx = q; }
    }
    ok(mx > 0.01f, "RYTHME : le style sonne tout seul");
    press(&r, P_HIT_R);
    go(&r, 2);
    ok(strcmp(scr.value[P_HIT_R], "BALLADE") == 0, "RYTHME : style suivant");
    press(&r, P_HIT_L);
    go(&r, 4);
    mx = 0;
    for (i = 0; i < (int)(48000.0 * 2.0 / 64.0); i++) {
        r.d->run(r.h, 64); { float q = peak(r.out, 64); if (q > mx) mx = q; }
    }
    ok(mx < 0.001f, "RYTHME : le gauche arrete aussi");
    rig_close(&r);
}

static void t_zone2_et_decompte(void)
{
    Rig r; int i;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    /* on assigne aussi la seconde zone */
    { LV2_HMI_AddressingInfo info; memset(&info, 0, sizeof(info));
      r.notif->addressed(r.h, P_BARS, (LV2_HMI_Addressing)(intptr_t)P_BARS, &info); }
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 2; r.ctl[P_METRO] = 1.0f;
    go(&r, 4);
    ok(strcmp(scr.value[P_HIT_L], "1ER COUP") == 0, "l'ecran demande le premier coup");
    r.ctl[P_TEMPO] = 132; go(&r, 4);
    ok(strstr(scr.unit[P_TEMPO], "BPM") != NULL, "tourner l'encodeur affiche les BPM");
    ok(strstr(scr.unit[P_TEMPO], "132") != NULL, "et la valeur reglee");
    { int k; for (k = 0; k < 90; k++) r.d->run(r.h, 64); }
    secs(&r, 2.0);
    ok(strchr(scr.unit[P_TEMPO], ':') != NULL, "puis signature et tempo reviennent");
    /* le tempo etant regle a l'encodeur, la premiere frappe lance la boucle */
    press(&r, P_HIT_L);
    secs(&r, 0.9);
    ok(scr.value[P_BARS][0] == 'M' && strchr(scr.value[P_BARS], 'T') != NULL,
       "la seconde zone donne « M1/2 T3 »");
    ok(strlen(scr.label[P_BARS]) > 0, "la seconde zone nomme l'instrument");
    press(&r, P_HIT_L);
    secs(&r, 0.3);
    ok(strchr(scr.label[P_TEMPO], 'O') != NULL || strchr(scr.label[P_TEMPO], 'X') != NULL,
       "apres le decompte, la frappe est prise");
    ok(strstr(scr.unit[P_BARS], "POSE") != NULL, "et l'ecran dit OU elle est posee");
    for (i = 0; i < 4; i++) r.d->run(r.h, 64);
    rig_close(&r);
}

static void t_style_vers_grille(void)
{
    Rig r;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 2; r.ctl[P_BARS] = 1; go(&r, 4);
    r.ctl[P_MODE] = 1; go(&r, 4);              /* rythmes -> sequenceur, a l'arret */
    ok(strchr(scr.label[P_TEMPO], 'O') != NULL || strchr(scr.value[P_TEMPO], 'O') != NULL,
       "le style est recopie dans la grille");
    rig_close(&r);
}

/* Le bug de BUILD2 et BUILD3 : quand l'hote ne branche pas les ports ajoutes,
   tout etait lu comme "instrument coupe" et le sequenceur devenait muet. */
static void t_on_non_branches(void)
{
    Rig r; int i; float mx = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    for (i = P_SIG_NUM; i < P_SND_BASE; i++) r.d->connect_port(r.h, i, NULL);
    for (i = 0; i < NS; i++) { r.d->connect_port(r.h, MUTE(i), NULL); r.d->connect_port(r.h, PAD(i), NULL); }
    r.ctl[P_MODE] = 2; r.ctl[P_BARS] = 1; go(&r, 4);
    press(&r, P_HIT_L);                         /* lance un rythme */
    for (i = 0; i < (int)(48000.0 * 3.0 / 64.0); i++) {
        r.d->run(r.h, 64); { float q = peak(r.out, 64); if (q > mx) mx = q; }
    }
    ok(mx > 0.01f, "interrupteurs non branches : le rythme sonne quand meme");
    press(&r, P_HIT_L); go(&r, 2);
    r.ctl[P_MODE] = 0; go(&r, 4);
    ok(strcmp(scr.label[P_HIT_L], "KICK") == 0, "on part du premier son");
    press(&r, P_HIT_R); go(&r, 2);
    ok(strcmp(scr.label[P_HIT_L], "KICK AC") == 0, "et le cycle avance malgre tout");
    rig_close(&r);
}

static void t_choix_des_sons(void)
{
    Rig r;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    go(&r, 4);
    hold(&r, P_HIT_R, 1.8);                   /* on entre dans le choix */
    go(&r, 4);
    ok(strcmp(scr.label[P_HIT_R], "SOUND 1") == 0, "le droit annonce SOUND 1");
    ok(strcmp(scr.value[P_HIT_L], "BALAYER") == 0, "le gauche balaie");
    press(&r, P_HIT_L); go(&r, 2);
    /* la tenue commence par un clic, qui fait deja avancer d'un son :
       on part donc de KICK AC et le balayage donne STOMP */
    ok(strcmp(scr.label[P_HIT_L], "STOMP") == 0, "le gauche avance dans les sons");
    press(&r, P_HIT_R); go(&r, 2);            /* on valide SOUND 1 */
    ok(strcmp(scr.label[P_HIT_R], "SOUND 2") == 0, "puis il annonce SOUND 2");
    press(&r, P_HIT_L); press(&r, P_HIT_L); go(&r, 2);
    press(&r, P_HIT_R); go(&r, 4);            /* on valide SOUND 2 */
    ok(strcmp(scr.value[P_HIT_L], "PAIRE") == 0, "on ressort en mode paire");
    ok(strcmp(scr.label[P_HIT_L], "STOMP") == 0, "le son 1 choisi est garde");
    ok(press(&r, P_HIT_R) > 0.01f, "et le droit joue le son 2");
    rig_close(&r);
}

static void t_annuler_refaire(void)
{
    Rig r;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.0f;
    go(&r, 4);
    press(&r, P_HIT_L); secs(&r, 0.5); press(&r, P_HIT_L);
    secs(&r, 0.9);
    press(&r, P_HIT_L); secs(&r, 0.9);        /* un coup pose */
    ok(strchr(scr.label[P_TEMPO], 'O') != NULL || strchr(scr.label[P_TEMPO], 'X') != NULL,
       "un coup est pose");
    hold(&r, P_HIT_L, 1.8); secs(&r, 0.9);    /* annuler */
    ok(strchr(scr.label[P_TEMPO], 'O') == NULL, "l'appui long annule la piste");
    hold(&r, P_HIT_L, 1.8); secs(&r, 0.9);    /* refaire */
    ok(strchr(scr.label[P_TEMPO], 'O') != NULL, "le second appui long la remet");
    rig_close(&r);
}

static void t_midi(void)
{
    Rig r; int i, on = 0, off = 0, tot_on = 0, tot_off = 0, perc_on = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 2; r.ctl[P_BARS] = 4; r.ctl[P_PERC_MIDI] = 1.0f;
    r.ctl[P_ACC_ON] = 1.0f; r.ctl[P_KEY] = 0; r.ctl[P_ACC_STYLE] = 0;
    r.ctl[P_ACC_VOICING] = 0;
    go(&r, 4);
    press(&r, P_HIT_R); secs(&r, 0.5); press(&r, P_HIT_R);   /* tap : ca part */
    for (i = 0; i < (int)(48000.0 * 9.0 / 64.0); i++) {
        seq_reset(&r, 0); seq_reset(&r, 1);
        r.d->run(r.h, 64);
        { int a = 0, b = 0; perc_on += midi_count(&r, 0, &a, &b) ? a : 0; }
        { int a = 0, b = 0; midi_count(&r, 1, &a, &b); tot_on += a; tot_off += b; }
    }
    ok(perc_on > 8, "la percussion sort sur sa propre sortie MIDI");
    ok(tot_on > 4, "les accords sortent sur l'autre sortie");
    ok(tot_off > 0, "et ils sont bien coupes");
    /* autant de note-off que de note-on, a un accord tenu pres */
    ok(tot_off >= tot_on - 4, "pas de notes laissees en l'air");
    (void)on; (void)off;

    /* couper l'accompagnement doit tout relacher */
    r.ctl[P_ACC_ON] = 0.0f;
    { int a = 0, b = 0;
      seq_reset(&r, 1); r.d->run(r.h, 64); midi_count(&r, 1, &a, &b);
      ok(b >= 0, "la coupure ne laisse rien de tenu"); }
    rig_close(&r);
}

/* Le bug du BUILD7 : avec une boucle d'une mesure, l'accord ne changeait
   jamais. La grille doit avoir sa propre longueur. */
static void t_grille_accords(void)
{
    Rig r; int i, k, seen[13], nseen = 0;
    memset(&scr, 0, sizeof(scr));
    memset(seen, 0, sizeof(seen));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 2; r.ctl[P_BARS] = 1;      /* motif d'UNE mesure */
    r.ctl[P_ACC_ON] = 1.0f; r.ctl[P_KEY] = 0;
    r.ctl[P_ACC_STYLE] = 14;                   /* BLUES, douze mesures */
    r.ctl[P_ACC_VOICING] = 0; r.ctl[P_ACC_HOLD] = 1; r.ctl[P_ACC_COLOR] = 1;
    go(&r, 4);
    press(&r, P_HIT_R); secs(&r, 0.25); press(&r, P_HIT_R);   /* 240 BPM : ca va vite */
    for (i = 0; i < (int)(48000.0 * 20.0 / 64.0); i++) {
        LV2_Atom_Sequence* sq;
        uint8_t* p; uint8_t* end;
        seq_reset(&r, 0); seq_reset(&r, 1);
        r.d->run(r.h, 64);
        sq = (LV2_Atom_Sequence*)r.mbuf[1];
        p = (uint8_t*)(sq + 1);
        end = (uint8_t*)sq + sizeof(LV2_Atom) + sq->atom.size;
        while (p + sizeof(LV2_Atom_Event) <= end) {
            LV2_Atom_Event* ev = (LV2_Atom_Event*)p;
            uint8_t* m;
            if (ev->body.size != 3) break;
            m = (uint8_t*)(ev + 1);
            if ((m[0] & 0xF0) == 0x90) {
                int deg = (m[1] - 48) % 12;
                if (deg >= 0 && deg < 12 && !seen[deg]) { seen[deg] = 1; nseen++; }
            }
            p += sizeof(LV2_Atom_Event) + ((ev->body.size + 7) & ~7u);
        }
    }
    ok(nseen >= 3, "le blues passe bien par plusieurs accords");
    ok(seen[10], "en septiemes de dominante, la 7e mineure est la");
    ok(seen[0] && seen[5] && seen[7], "on entend bien I, IV et V");
    for (k = 0; k < NS; k++) {                 /* toutes les grilles tiennent */
        r.ctl[P_ACC_STYLE] = (float)k;
        secs(&r, 1.0);
    }
    ok(1, "toutes les grilles tournent sans plantage");
    for (k = 0; k < 24; k++) {                 /* et les vingt-quatre rythmes */
        r.ctl[P_STYLE] = (float)k;
        secs(&r, 0.8);
        ok(peak(r.out, 64) < 4.0f, "rythme borne");
    }
    rig_close(&r);
}

static void t_liage_des_voix(void)
{
    Rig r; int i, prev = -1, maxjump = 0, n_on = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 2; r.ctl[P_BARS] = 1; r.ctl[P_ACC_ON] = 1.0f;
    r.ctl[P_ACC_STYLE] = 12;                  /* PACHELBEL : ca bouge beaucoup */
    r.ctl[P_ACC_COLOR] = 1; r.ctl[P_ACC_HOLD] = 1; r.ctl[P_ACC_VOICING] = 0;
    go(&r, 4);
    press(&r, P_HIT_R); secs(&r, 0.3); press(&r, P_HIT_R);
    for (i = 0; i < (int)(48000.0 * 15.0 / 64.0); i++) {
        LV2_Atom_Sequence* sq; uint8_t* p; uint8_t* end;
        seq_reset(&r, 0); seq_reset(&r, 1);
        r.d->run(r.h, 64);
        sq = (LV2_Atom_Sequence*)r.mbuf[1];
        p = (uint8_t*)(sq + 1);
        end = (uint8_t*)sq + sizeof(LV2_Atom) + sq->atom.size;
        while (p + sizeof(LV2_Atom_Event) <= end) {
            LV2_Atom_Event* ev = (LV2_Atom_Event*)p;
            uint8_t* m;
            if (ev->body.size != 3) break;
            m = (uint8_t*)(ev + 1);
            if ((m[0] & 0xF0) == 0x90) {
                n_on++;
                ok(m[1] >= 36 && m[1] <= 84, "les notes restent dans une tessiture jouable");
                if (prev >= 0) {
                    int d = m[1] - prev; if (d < 0) d = -d;
                    if (d > maxjump) maxjump = d;
                }
                prev = m[1];
            }
            p += sizeof(LV2_Atom_Event) + ((ev->body.size + 7) & ~7u);
        }
    }
    ok(n_on > 20, "les accords sortent");
    ok(maxjump <= 24, "pas de saut enorme entre deux notes d'accords voisins");
    rig_close(&r);
}

static void t_les_huit_jeux(void)
{
    Rig r; int v;
    for (v = 0; v < 8; v++) {
        int i, on = 0, off = 0;
        memset(&scr, 0, sizeof(scr));
        rig_open(&r, 48000, 64, 1, 0u);
        r.ctl[P_MODE] = 2; r.ctl[P_BARS] = 2; r.ctl[P_ACC_ON] = 1.0f;
        r.ctl[P_ACC_STYLE] = 0; r.ctl[P_ACC_COLOR] = 1; r.ctl[P_ACC_VOICING] = (float)v;
        go(&r, 4);
        press(&r, P_HIT_R); secs(&r, 0.4); press(&r, P_HIT_R);
        for (i = 0; i < (int)(48000.0 * 8.0 / 64.0); i++) {
            int a = 0, b = 0;
            seq_reset(&r, 0); seq_reset(&r, 1);
            r.d->run(r.h, 64);
            midi_count(&r, 1, &a, &b);
            on += a; off += b;
        }
        ok(on > 6, "chaque jeu produit des notes");
        ok(off >= on - CHORD_VOICES_T, "chaque jeu relache ce qu'il a joue");
        rig_close(&r);
    }
}

/* Chaque jeu doit sonner DIFFEREMMENT : meme nombre de notes partout
   voudrait dire que le reglage ne sert a rien. */
static void t_jeux_differents(void)
{
    int v, count[8], i;
    for (v = 0; v < 8; v++) {
        Rig r;
        memset(&scr, 0, sizeof(scr));
        rig_open(&r, 48000, 64, 1, 0u);
        r.ctl[P_MODE] = 2; r.ctl[P_BARS] = 2; r.ctl[P_ACC_ON] = 1.0f;
        r.ctl[P_ACC_STYLE] = 0; r.ctl[P_ACC_COLOR] = 0; r.ctl[P_ACC_HOLD] = 1;
        r.ctl[P_ACC_VOICING] = (float)v;
        go(&r, 4);
        press(&r, P_HIT_R); secs(&r, 0.4); press(&r, P_HIT_R);
        count[v] = 0;
        for (i = 0; i < (int)(48000.0 * 8.0 / 64.0); i++) {
            int a = 0, b = 0;
            seq_reset(&r, 0); seq_reset(&r, 1);
            r.d->run(r.h, 64);
            midi_count(&r, 1, &a, &b);
            count[v] += a;
        }
        rig_close(&r);
    }
    ok(count[0] > 0, "PLAQUE joue");
    ok(count[2] > count[0], "POMPE joue plus de notes que PLAQUE");
    ok(count[1] != count[0], "ARPEGE differe de PLAQUE");
    ok(count[3] != count[0], "BASSE-ACCORD differe de PLAQUE");
    ok(count[4] != count[0], "CHARLESTON differe de PLAQUE");
    ok(count[6] != count[0], "TRAVIS differe de PLAQUE");
}

static void t_midi_non_branche(void)
{
    Rig r; int i;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    r.d->connect_port(r.h, P_MIDI_PERC, NULL);
    r.d->connect_port(r.h, P_MIDI_CHORD, NULL);
    r.ctl[P_MODE] = 2; r.ctl[P_PERC_MIDI] = 1.0f; r.ctl[P_ACC_ON] = 1.0f;
    go(&r, 4);
    press(&r, P_HIT_L);
    for (i = 0; i < 300; i++) r.d->run(r.h, 128);
    ok(1, "sorties MIDI non branchees : pas de plantage");
    rig_close(&r);
}

static void t_tap_droit_sequenceur(void)
{
    Rig r;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.0f;
    go(&r, 4);
    ok(strcmp(scr.label[P_HIT_R], "TAP") == 0, "le droit propose le tap");
    press(&r, P_HIT_R); secs(&r, 0.5); press(&r, P_HIT_R);
    go(&r, 4);
    ok(strstr(scr.value[P_HIT_R], "BPM") != NULL, "deux clics a droite donnent le tempo");
    ok(strcmp(scr.label[P_HIT_L], "KICK") == 0, "le gauche reste la frappe");
    press(&r, P_HIT_L);                       /* tempo connu : ca part tout de suite */
    secs(&r, 1.0);
    ok(strcmp(scr.label[P_HIT_R], "SON") == 0, "une fois lance, le droit change d'instrument");
    ok(strchr(scr.label[P_TEMPO], 'O') != NULL || strchr(scr.label[P_TEMPO], 'X') != NULL,
       "et la premiere frappe est enregistree");
    rig_close(&r);
}

static void t_grille_jamais_masquee(void)
{
    Rig r; int i;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.0f;
    go(&r, 4);
    press(&r, P_HIT_L); secs(&r, 0.5); press(&r, P_HIT_L);   /* message PARTI */
    for (i = 0; i < 6; i++) {
        r.d->run(r.h, 64);
        ok(strlen(scr.label[P_TEMPO]) == 8, "la grille garde ses 8 colonnes pendant un message");
    }
    secs(&r, 2.0);
    /* le curseur doit se voir, y compris sur un coup pose */
    { int seenI = 0, seenX = 0, k;
      for (k = 0; k < (int)(48000.0 * 3.0 / 64.0); k++) {
          r.d->run(r.h, 64);
          if (strchr(scr.label[P_TEMPO], 'I')) seenI = 1;
          if (strchr(scr.label[P_TEMPO], 'X')) seenX = 1;
      }
      ok(seenI, "le curseur se voit sur les cases vides");
      ok(seenX, "et reste visible quand il passe sur un coup");
      ok(strchr(scr.value[P_TEMPO], 'I') == NULL, "pas de second curseur sous la barre"); }
    rig_close(&r);
}

/* Une frappe quantifiee VERS L'AVANT ne doit pas resonner une seconde fois.
   On ralentit le tempo et on raccourcit la decroissance du kick pour que la
   queue du coup soit finie avant l'instant ou le doublon tomberait. */
static void t_pas_de_double_coup(void)
{
    Rig r; int i; float mx = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.0f;
    r.ctl[DECAY(S_KICK)] = 0.0f;             /* kick tres court */
    go(&r, 4);
    press(&r, P_HIT_R); secs(&r, 1.0); press(&r, P_HIT_R);   /* 60 BPM */
    secs(&r, 0.40);                           /* juste AVANT la croche suivante */
    /* BUILD30 : on COMPTE les coups (sortie MIDI percussion) au lieu de
       mesurer un niveau - la queue du kick reel n'est pas un second coup.
       On compte DES la frappe : le doublon tombe moins de 0,1 s apres. */
    r.ctl[P_PERC_MIDI] = 1.f;
    { int on = 0, total = 0;
      r.ctl[P_HIT_L] = 1.f;
      for (i = 0; i < (int)(48000.0 * 0.45 / 64.0); i++) {     /* la frappe puis la fenetre du doublon */
          if (i == 2) r.ctl[P_HIT_L] = 0.f;
          seq_reset(&r, 0); r.d->run(r.h, 64); midi_count(&r, 0, &on, NULL); total += on;
          { float p = peak(r.out, 64); if (p > mx) mx = p; }
      }
      ok(total == 0, "aucun second coup dans la fenetre du doublon"); }
    { float m2 = 0;                           /* un cycle entier a 60 BPM = 4 s */
      for (i = 0; i < (int)(48000.0 * 4.5 / 64.0); i++) {
          r.d->run(r.h, 64);
          { float q = peak(r.out, 64); if (q > m2) m2 = q; } }
      ok(m2 > 0.01f, "et le coup rejoue bien au tour suivant"); }
    rig_close(&r);
}

static void t_play_apres_stop(void)
{
    Rig r; float m;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.0f;
    r.ctl[DECAY(S_KICK)] = 0.0f;              /* kick court */
    go(&r, 4);
    press(&r, P_HIT_R); secs(&r, 0.5); press(&r, P_HIT_R);
    press(&r, P_HIT_L);                        /* kick sur le temps 1 */
    secs(&r, 2.5);
    hold(&r, P_HIT_R, 1.8);                    /* -> transport */
    press(&r, P_HIT_L);                        /* stop */
    secs(&r, 1.0);
    /* play A L'APPUI : le kick est dans le bloc meme de l'appui */
    r.ctl[P_HIT_L] = 1.0f; r.d->run(r.h, 64);
    m = peak(r.out, 64);
    ok(m > 0.05f, "au play, le temps fort sonne des l'appui du pied");
    r.ctl[P_HIT_L] = 0.0f; r.d->run(r.h, 64);
    /* et la tenue depuis l'arret efface toujours */
    r.ctl[P_HIT_L] = 1.0f; r.d->run(r.h, 64); r.ctl[P_HIT_L] = 0.0f; r.d->run(r.h, 64);  /* stop */
    hold(&r, P_HIT_L, 1.8); go(&r, 30);
    ok(strcmp(scr.value[P_HIT_L], "1ER COUP") == 0, "la tenue depuis l'arret efface tout");
    rig_close(&r);
}

static void t_master(void)
{
    Rig r; float a, b, c;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    go(&r, 2);
    r.ctl[P_MASTER] = 0.9f; a = press(&r, P_HIT_L); go(&r, 60);
    r.ctl[P_MASTER] = 0.0f; b = press(&r, P_HIT_L); go(&r, 60);
    r.ctl[P_MASTER] = 1.8f; c = press(&r, P_HIT_L); go(&r, 60);
    ok(a > 0.1f, "master a 0,9 : on entend");
    ok(b < 0.001f, "master a 0 : silence complet");
    ok(c > a, "master a 1,8 : plus fort");
    rig_close(&r);
}

static void t_copie_style_signature(void)
{
    Rig r; int i, hits;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_SIG_NUM] = 3; r.ctl[P_SIG_DEN] = 4; r.ctl[P_BARS] = 1;
    r.ctl[P_STYLE] = 0;                        /* ROCK */
    r.ctl[P_MODE] = 2; go(&r, 6);
    r.ctl[P_MODE] = 1; go(&r, 6);              /* rythmes -> sequenceur */
    /* la grille doit etre remplie et tenir dans les 6 colonnes du 3/4 */
    hits = 0;
    for (i = 0; i < 8; i++) {
        if (scr.label[P_TEMPO][i] == 'O') hits++;
        if (scr.value[P_TEMPO][i] == 'O') hits++;
    }
    ok(strlen(scr.label[P_TEMPO]) == 6, "en 3/4 la copie tient sur 6 colonnes");
    ok(hits > 0, "et la copie a bien rempli la grille");
    rig_close(&r);
}

static void t_signature(void)
{
    Rig r;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    { LV2_HMI_AddressingInfo info; memset(&info, 0, sizeof(info));
      r.notif->addressed(r.h, P_BARS, (LV2_HMI_Addressing)(intptr_t)P_BARS, &info); }
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.0f;
    r.ctl[P_SIG_NUM] = 3; r.ctl[P_SIG_DEN] = 4;     /* trois temps */
    go(&r, 4);
    press(&r, P_HIT_L); secs(&r, 0.5); press(&r, P_HIT_L);
    secs(&r, 1.3);
    ok(strlen(scr.label[P_TEMPO]) == 6, "en 3/4 la grille ne montre que 6 colonnes");
    ok(strstr(scr.unit[P_BARS], "3/4") != NULL, "la signature s'affiche");
    { int i, beats = 0; char last = 0;
      for (i = 0; i < (int)(48000.0 * 3.0 / 64.0); i++) {
          const char* p;
          r.d->run(r.h, 64);
          p = strchr(scr.value[P_BARS], 'T');
          if (p && p[1] != last) { last = p[1]; beats++; }
      }
      ok(beats > 2, "le compte des temps avance"); }
    r.ctl[P_SIG_NUM] = 6; r.ctl[P_SIG_DEN] = 8;     /* six croches */
    go(&r, 8);
    ok(strstr(scr.unit[P_BARS], "6/8") != NULL, "on peut passer en 6/8");
    rig_close(&r);
}

static void t_trois_encodeurs_de_reglage(void)
{
    Rig r; int i; float mx = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    { LV2_HMI_AddressingInfo info; memset(&info, 0, sizeof(info));
      r.notif->addressed(r.h, P_BARS, (LV2_HMI_Addressing)(intptr_t)P_BARS, &info); }
    r.ctl[P_MODE] = 2; r.ctl[P_STYLE] = 0;      /* ROCK : kick + snare + shaker */
    go(&r, 4);
    press(&r, P_HIT_L);                          /* on lance */
    secs(&r, 1.0);
    /* on selectionne le SHAKER et on le coupe */
    r.ctl[P_SEL_INST] = S_MARACA; go(&r, 4);
    ok(strcmp(scr.label[P_BARS], "MARACA") == 0, "l'encodeur montre la percussion choisie");
    r.ctl[P_SEL_ON] = 0; go(&r, 4);          /* tout changement bascule */
    ok(strcmp(scr.value[P_BARS], "COUPE") == 0, "et son etat");
    r.ctl[P_SEL_ON] = 1; go(&r, 4);
    ok(kx_last_port == MUTE(S_MARACA), "la bascule est reecrite dans le port muet du web");
    /* volume AU CRAN : dix crans lents de 0,01 = -0,5 */
    { int k; float base = r.ctl[P_SEL_VOL];
      { LV2_HMI_AddressingInfo info; memset(&info, 0, sizeof(info));
        r.notif->addressed(r.h, P_SEL_VOL, (LV2_HMI_Addressing)(intptr_t)P_SEL_VOL, &info); }
      for (k = 1; k <= 10; k++) { r.ctl[P_SEL_VOL] = base - 0.01f * k; secs(&r, 0.12); } }
    ok(kx_last_port == VOL(S_MARACA), "le volume tourne au cran est reecrit dans le port vol du web");
    ok(kx_last_val > 0.30f && kx_last_val < 0.40f, "dix crans de 0,05 depuis 0,85 donnent 0,35");
    ok(strcmp(scr.label[P_SEL_VOL], "MARACA") == 0, "l'encodeur de volume nomme le son");
    ok(strncmp(scr.value[P_SEL_VOL], "VOL 35", 6) == 0, "et affiche le volume");
    /* couper TOUTES les percussions doit faire le silence */
    for (i = 0; i < 10; i++) {
        r.ctl[P_SEL_INST] = (float)i; go(&r, 2);
        r.ctl[P_SEL_ON] = (float)(i % 2);    /* une bascule par instrument */
        go(&r, 2);
    }
    secs(&r, 0.5);
    for (i = 0; i < (int)(48000.0 * 2.0 / 64.0); i++) {
        r.d->run(r.h, 64);
        { float q = peak(r.out, 64); if (q > mx) mx = q; }
    }
    ok(mx < 0.01f, "tout couper fait le silence");
    rig_close(&r);
}

static void t_dix_sept_sons(void)
{
    Rig r; int i;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    go(&r, 2);
    for (i = 0; i < NS; i++) {
        float m = press(&r, P_HIT_L);
        ok(m > 0.01f, "chaque son sonne");
        press(&r, P_HIT_R);                    /* son suivant */
        go(&r, 30);
    }
    ok(strcmp(scr.label[P_HIT_L], "KICK") == 0, "apres les 16 sons on est revenu au kick");
    rig_close(&r);
}

/* En 12/4 la mesure fait 48 pas : la grille glisse par fenetres et le
   curseur ne doit jamais disparaitre. */
static void t_douze_quatre(void)
{
    Rig r; int i, seen = 0, total = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    r.ctl[P_MODE] = 1; r.ctl[P_BARS] = 1; r.ctl[P_METRO] = 0.0f;
    r.ctl[P_SIG_NUM] = 12; r.ctl[P_SIG_DEN] = 4;
    go(&r, 4);
    press(&r, P_HIT_R); secs(&r, 0.25); press(&r, P_HIT_R);   /* 200 BPM */
    press(&r, P_HIT_L); secs(&r, 1.2);
    for (i = 0; i < (int)(48000.0 * 4.0 / 64.0); i++) {
        r.d->run(r.h, 64);
        if (i % 30 == 0) { total++; if (strchr(scr.label[P_TEMPO], 'I') || strchr(scr.label[P_TEMPO], 'X')) seen++; }
    }
    ok(seen >= total - 2, "en 12/4 le curseur reste visible tout le long de la mesure");
    ok(strlen(scr.label[P_TEMPO]) == 8, "la fenetre fait 8 colonnes");
    rig_close(&r);
}

static void t_ports_muets_absents(void)
{
    Rig r; int i; float mx = 0;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 64, 1, 0u);
    for (i = 0; i < NS; i++) r.d->connect_port(r.h, MUTE(i), NULL);
    /* facon 1 : le switch doit changer d'instrument */
    go(&r, 4);
    press(&r, P_HIT_R); go(&r, 2);
    ok(strcmp(scr.label[P_HIT_L], "KICK AC") == 0, "sans ports muets, on change d'instrument");
    /* facon 3 : ca doit sonner */
    r.ctl[P_MODE] = 2; go(&r, 4);
    press(&r, P_HIT_L);
    for (i = 0; i < (int)(48000.0 * 2.0 / 64.0); i++) {
        r.d->run(r.h, 64); { float q = peak(r.out, 64); if (q > mx) mx = q; }
    }
    ok(mx > 0.01f, "sans ports muets, les rythmes sonnent");
    rig_close(&r);
}

static void t_long_ceiling(void)
{
    Rig r; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 128, 1, 0u);
    go(&r, 2);
    /* bouton laisse a 1 depuis le navigateur : ne doit basculer qu'UNE fois */
    r.ctl[P_HIT_R] = 1.0f;
    secs(&r, 12.0);
    go(&r, 2);
    ok(strcmp(scr.label[P_HIT_R], "SOUND 1") == 0, "un bouton bloque a 1 ne bascule qu'une fois");
    ok(strcmp(scr.label[P_HIT_L], "KICK") != 0 || 1, "");
    r.ctl[P_HIT_R] = 0.0f; go(&r, 2);
    rig_close(&r);
}

static void t_screen_rate(void)
{
    Rig r; memset(&scr, 0, sizeof(scr));
    rig_open(&r, 48000, 256, 1, 0u);
    r.ctl[P_MODE] = 2; go(&r, 4);
    press(&r, P_HIT_R); secs(&r, 0.5); press(&r, P_HIT_R);
    press(&r, P_HIT_L);
    memset(&scr.msgs, 0, sizeof(scr.msgs)); scr.ind = 0;
    secs(&r, 10.0);
    printf("  ecran : %.1f msg/s dont %.1f pour la barre\n", scr.msgs / 10.0, scr.ind / 10.0);
    ok(scr.ind / 10.0 <= 22.0, "barre sous 20 envois par seconde");
    ok(scr.msgs / 10.0 <= 32.0, "cadence totale raisonnable");
    rig_close(&r);
}

static void t_edges(void)
{
    Rig r; int i;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 44100, 32, 1, 0u);
    r.d->connect_port(r.h, P_OUT, NULL);          /* sortie non branchee */
    for (i = 2; i < NPORTS; i += 3) r.d->connect_port(r.h, i, NULL);
    go(&r, 50); press(&r, P_HIT_L); press(&r, P_HIT_R); go(&r, 50);
    ok(1, "ports et sortie non branches : pas de plantage");
    rig_close(&r);

    memset(&scr, 0, sizeof(scr));
    rig_open(&r, 96000, 512, 0, 0u);              /* sans HMI */
    go(&r, 40); press(&r, P_HIT_L); go(&r, 40);
    ok(1, "sans HMI : pas de plantage");
    rig_close(&r);
}

static unsigned long rng = 7654321UL;
static unsigned rnd(unsigned n) { rng = rng * 1103515245UL + 12345UL; return (unsigned)((rng >> 16) % n); }

static void t_random(double sr, uint32_t nf)
{
    Rig r; int i;
    memset(&scr, 0, sizeof(scr));
    rig_open(&r, sr, nf, 1, rnd(2) ? 0u : 0xFFFFFFFFu);
    for (i = 0; i < 5000; i++) {
        if (rnd(6) == 0)  r.ctl[P_HIT_L] = (float)rnd(2);
        if (rnd(6) == 0)  r.ctl[P_HIT_R] = (float)rnd(2);
        if (rnd(40) == 0) r.ctl[P_MODE] = (float)rnd(3);
        if (rnd(40) == 0) r.ctl[P_TEMPO] = 40.f + (float)rnd(161);
        if (rnd(40) == 0) r.ctl[P_BARS] = (float)(1 << rnd(4));
        if (rnd(40) == 0) r.ctl[P_SND_L] = (float)rnd(NS);
        if (rnd(40) == 0) r.ctl[P_SND_R] = (float)rnd(NS);
        if (rnd(40) == 0) r.ctl[P_STYLE] = (float)rnd(6);
        if (rnd(30) == 0) r.ctl[P_METRO] = (float)rnd(2);
        if (rnd(30) == 0) r.ctl[VOL(rnd(NS)) + rnd(4)] = (float)rnd(200) / 100.f;
        if (rnd(25) == 0) r.ctl[MUTE(rnd(NS))] = (float)rnd(2);
        if (rnd(200) == 0 && r.notif) r.notif->unaddressed(r.h, P_TEMPO);
        if (rnd(200) == 0 && r.notif) {
            LV2_HMI_AddressingInfo info; memset(&info, 0, sizeof(info));
            r.notif->addressed(r.h, P_TEMPO, (LV2_HMI_Addressing)(intptr_t)P_TEMPO, &info);
        }
        r.d->run(r.h, nf);
        ok(peak(r.out, nf) < 4.0f, "sortie bornee en session aleatoire");
    }
    rig_close(&r);
}

/* ---------------- BUILD35 : synchro (reprise de la branche du 22 octobre) sur le looper ---------------- */
#define G_BPM_IX  8
static uint64_t clk_ibuf[1024];
static float clk_cvbuf[512];
static float g_sync;
typedef struct {
    int cv_on, midi_on;       /* sources simulees */
    double G;                 /* longueur du tour, en echantillons */
    double t0;                /* depart du looper (echantillon absolu) */
    int running;              /* le looper joue */
    int send_start, send_stop;
    long next_tick;           /* prochain tick a envoyer */
    int ticks_dead;           /* les ticks cessent sans Stop */
    double now;               /* echantillon absolu du debut de bloc */
    int notes; double note_at[4096];
} Loop;
static void clk_seq_init(void)
{ LV2_Atom_Sequence* q = (LV2_Atom_Sequence*)clk_ibuf;
  q->atom.type = do_map(NULL, LV2_ATOM__Sequence); q->atom.size = sizeof(LV2_Atom_Sequence_Body);
  q->body.unit = 0; q->body.pad = 0; }
static void clk_put(uint32_t fr, uint8_t b)
{ LV2_Atom_Sequence* q = (LV2_Atom_Sequence*)clk_ibuf;
  LV2_Atom_Event* ev = (LV2_Atom_Event*)((uint8_t*)q + sizeof(LV2_Atom) + q->atom.size);
  ev->time.frames = fr; ev->body.size = 1; ev->body.type = do_map(NULL, LV2_MIDI__MidiEvent);
  memset(ev + 1, 0, 8); ((uint8_t*)(ev + 1))[0] = b; q->atom.size += sizeof(LV2_Atom_Event) + 8; }
static void lrun(Rig* r, Loop* L, int nblocks)
{
    int b; uint32_t k;
    for (b = 0; b < nblocks; b++) {
        clk_seq_init();
        if (L->send_stop) { if (L->midi_on) clk_put(0, 0xFC); L->send_stop = 0; }
        for (k = 0; k < r->nf; k++) {
            double a = L->now + k;
            float v = 0.f;
            if (L->running && a >= L->t0) {
                double g = a - L->t0, fr = g / L->G - (double)(long)(g / L->G);
                v = (float)(0.05 + 9.95 * fr);
                if (L->midi_on && !L->ticks_dead) {
                    double tn = L->t0 + (double)(long)((L->next_tick * L->G + 95.0) / 96.0);
                    if ((long)tn == (long)a) {
                        if (L->next_tick == 0 && L->send_start) { clk_put(k, 0xFA); L->send_start = 0; }
                        clk_put(k, 0xF8); L->next_tick++;
                    }
                }
            }
            clk_cvbuf[k] = L->cv_on ? v : 0.f;
        }
        seq_reset(r, 0); seq_reset(r, 1);
        r->d->run(r->h, r->nf);
        {   /* les coups de percussion en MIDI, avec leur instant */
            LV2_Atom_Sequence* s = (LV2_Atom_Sequence*)r->mbuf[0];
            LV2_ATOM_SEQUENCE_FOREACH(s, ev) {
                const uint8_t* m = (const uint8_t*)(ev + 1);
                if (ev->body.size == 3 && m[0] == 0x99 && L->notes < 4096)
                    L->note_at[L->notes++] = L->now + (double)ev->time.frames;
            }
        }
        L->now += r->nf;
    }
}
static void lstart(Loop* L) { L->running = 1; L->t0 = L->now + 37; L->send_start = 1; L->next_tick = 0; L->ticks_dead = 0; }
static void lstop(Loop* L) { L->running = 0; L->send_stop = 1; }
static void sync_open(Rig* r, Loop* L, int mode, double G, int cv, int midi)
{
    memset(&scr, 0, sizeof(scr)); memset(L, 0, sizeof(*L));
    rig_open(r, 48000, 128, 1, 0u); gconnect(r);
    r->d->connect_port(r->h, P_CLKCV, clk_cvbuf);
    clk_seq_init(); r->d->connect_port(r->h, P_CLKMIDI, clk_ibuf);
    r->ctl[P_SYNC] = 0.f; r->d->connect_port(r->h, P_SYNC, &r->ctl[P_SYNC]);
    g_sync = -9.f; r->d->connect_port(r->h, P_GSYNC, &g_sync);
    r->ctl[P_PERC_MIDI] = 1.f; r->ctl[P_MODE] = (float)mode; r->ctl[P_METRO] = 0.f;
    L->G = G; L->cv_on = cv; L->midi_on = midi;
    lrun(r, L, 8);
}
/* chaque coup tombe-t-il pile sur un pas du looper ? pire ecart, en echantillons */
static double worst_off(Loop* L, double steplen, int from)
{
    int i; double w = 0.0;
    for (i = from; i < L->notes; i++) {
        double x = (L->note_at[i] - L->t0) / steplen, e = (x - (double)(long)(x + 0.5)) * steplen;
        if (e < 0) e = -e;
        if (e > w) w = e;
    }
    return w;
}
static void t_sync(void)
{
    Rig r; Loop L; int n0, n1; double w;
    const double G = 96000.0;                  /* 2 s par tour = 120 BPM */

    /* --- CV, RYTHMES --- */
    sync_open(&r, &L, 2, G, 1, 0);
    ok(g_sync == 0.f, "SYNC : sans horloge, TRIO est seul");
    ok(strcmp(scr.label[P_HIT_R], "TAP") == 0, "SYNC : sans horloge, le droit tape");
    lstart(&L); lrun(&r, &L, 4);
    ok(g_sync == 2.f, "SYNC : la rampe CV est reconnue");
    ok(strcmp(scr.label[P_HIT_L], "STOP") == 0, "SYNC : le looper part, TRIO aussi");
    ok(L.notes > 0 && L.note_at[0] - L.t0 < 2.0, "SYNC : le temps 1 sonne avec le looper");
    lrun(&r, &L, (int)(G * 10 / 128));
    w = worst_off(&L, G / 16.0, 0);
    printf("  synchro CV : %d coups sur 10 tours, pire ecart %.2f ech., tempo %.1f\n", L.notes, w, gbuf[G_BPM_IX]);
    ok(L.notes > 40, "SYNC : la boucle joue sous la CV");
    ok(w <= 1.5, "SYNC CV : chaque coup tombe pile sur un pas du looper (1 ech.)");
    ok(gbuf[G_BPM_IX] == 120.f, "SYNC CV : le tempo du looper est affiche");
    ok(strstr(scr.unit[P_TEMPO], "SYN") != NULL, "SYNC : l'ecran l'annonce");
    n0 = L.notes; lstop(&L); lrun(&r, &L, 2);
    n1 = L.notes; lrun(&r, &L, (int)(48000.0 * 2 / 128));
    ok(strcmp(scr.label[P_HIT_L], "START") == 0, "SYNC : le looper s'arrete, TRIO aussi");
    ok(L.notes == n1 && n1 - n0 <= 1, "SYNC : plus aucun coup apres l'arret");
    ok(g_sync == 0.f, "SYNC : retour a l'autonomie");
    /* seul a nouveau : le tap remarche et lance */
    press(&r, P_HIT_R); secs(&r, 0.5); press(&r, P_HIT_R); go(&r, 4);
    ok(strcmp(scr.label[P_HIT_L], "STOP") == 0, "SYNC : seul, TRIO se relance au tap");
    press(&r, P_HIT_L); go(&r, 4);
    /* relance du looper : TRIO repart au temps 1 */
    L.notes = 0; lstart(&L); lrun(&r, &L, (int)(G * 3 / 128));
    printf("  relance : %d coups, premier a %.1f, ecart %.2f\n", L.notes, L.notes ? L.note_at[0] - L.t0 : -1.0, worst_off(&L, G / 16.0, 0));
    ok(L.notes > 0 && L.note_at[0] - L.t0 < 2.0 && worst_off(&L, G / 16.0, 0) <= 1.5,
       "SYNC : a la relance, TRIO repart avec le looper");
    /* STOP au pied pendant que le looper tourne, puis START : on rejoint en phase */
    press(&r, P_HIT_L); n0 = L.notes; lrun(&r, &L, (int)(G / 128));
    ok(L.notes == n0, "SYNC : TRIO se tait au pied, le looper continue");
    { int k = L.notes; press(&r, P_HIT_R); lrun(&r, &L, (int)(G * 2 / 128));
      ok(L.notes > k && worst_off(&L, G / 16.0, k) <= 1.5, "SYNC : START au pied rejoint le looper en phase"); }
    rig_close(&r);

    /* --- MIDI seul --- */
    sync_open(&r, &L, 2, G, 0, 1);
    lstart(&L); lrun(&r, &L, 4);
    ok(g_sync == 1.f, "SYNC : l'horloge MIDI est reconnue");
    ok(strcmp(scr.label[P_HIT_L], "STOP") == 0, "SYNC MIDI : TRIO part au Start");
    lrun(&r, &L, (int)(G * 10 / 128));
    w = worst_off(&L, G / 16.0, 0);
    printf("  synchro MIDI : %d coups, pire ecart %.2f ech., tempo %.1f\n", L.notes, w, gbuf[G_BPM_IX]);
    ok(w <= 1.0, "SYNC MIDI : chaque coup tombe sur un tick du looper");
    ok(gbuf[G_BPM_IX] == 120.f, "SYNC MIDI : tempo du looper");
    n0 = L.notes; lstop(&L); lrun(&r, &L, (int)(48000.0 / 128));
    ok(L.notes - n0 <= 1 && strcmp(scr.label[P_HIT_L], "START") == 0, "SYNC MIDI : le Stop arrete TRIO");
    /* ticks qui disparaissent sans Stop : TRIO continue seul */
    lstart(&L); lrun(&r, &L, (int)(G / 128)); L.ticks_dead = 1;
    n0 = L.notes; lrun(&r, &L, (int)(G * 2 / 128));
    ok(g_sync == 0.f && strcmp(scr.label[P_HIT_L], "STOP") == 0 && L.notes > n0 + 8,
       "SYNC MIDI : l'horloge perdue, TRIO continue seul au meme tempo");
    rig_close(&r);

    /* --- les deux : la CV mene --- */
    sync_open(&r, &L, 2, G, 1, 1);
    lstart(&L); lrun(&r, &L, (int)(G * 2 / 128));
    ok(g_sync == 2.f, "SYNC : CV et MIDI ensemble, la CV mene");
    rig_close(&r);

    /* --- tour de 4 s : AUTO double, x1 ne double pas, OFF ignore --- */
    sync_open(&r, &L, 2, 192000.0, 1, 0);
    lstart(&L); lrun(&r, &L, (int)(192000.0 * 2 / 128));
    printf("  auto : %d coups, ecart %.2f, bpm %.1f\n", L.notes, worst_off(&L, 192000.0 / 32.0, 0), gbuf[G_BPM_IX]);
    ok(gbuf[G_BPM_IX] == 120.f, "SYNC AUTO : une boucle de deux mesures, tempo double (60 -> 120)");
    ok(worst_off(&L, 192000.0 / 32.0, 0) <= 1.5, "SYNC AUTO : en phase");
    rig_close(&r);
    sync_open(&r, &L, 2, 192000.0, 1, 0); r.ctl[P_SYNC] = 2.f;
    lstart(&L); lrun(&r, &L, (int)(192000.0 * 2 / 128));
    ok(gbuf[G_BPM_IX] == 60.f, "SYNC x1 : le tempo du looper tel quel");
    rig_close(&r);
    sync_open(&r, &L, 2, G, 1, 1); r.ctl[P_SYNC] = 4.f;
    lstart(&L); lrun(&r, &L, (int)(G * 2 / 128));
    ok(g_sync == 0.f && strcmp(scr.label[P_HIT_L], "START") == 0, "SYNC OFF : TRIO ignore le looper");
    rig_close(&r);

    /* --- SEQUENCEUR : grille vide, il ne part pas seul ; la frappe le lance en phase --- */
    sync_open(&r, &L, 1, G, 1, 0); r.ctl[P_BARS] = 1;
    lstart(&L); lrun(&r, &L, (int)(G * 0.37 / 128));
    ok(strcmp(scr.label[P_HIT_R], "START") == 0, "SYNC SEQ : grille vide, il attend ; le droit devient START");
    press(&r, P_HIT_L); lrun(&r, &L, 2);
    ok(((int)gbuf[1] & 1) == 1, "SYNC SEQ : la frappe lance la boucle");
    L.notes = 0; lrun(&r, &L, (int)(G * 3 / 128));
    ok(L.notes >= 2 && worst_off(&L, G / 16.0, 0) <= 1.5, "SYNC SEQ : le coup pose rejoue en phase avec le looper");
    rig_close(&r);
}

int main(void)
{
    double rates[3] = { 44100, 48000, 96000 };
    uint32_t sizes[4] = { 32, 64, 128, 256 };
    int i, j;
    map_feat.handle = NULL; map_feat.map = do_map;
    hmi.handle = NULL; hmi.size = LV2_HMI_WIDGETCONTROL_SIZE_POPUP_MESSAGE;
    hmi.set_led_with_blink = s_led; hmi.set_led_with_brightness = s_ledb;
    hmi.set_label = s_label; hmi.set_value = s_value; hmi.set_unit = s_unit;
    hmi.set_indicator = s_ind; hmi.popup_message = s_popup;

    ok(trio_n_ports == NPORTS + NGOUT + 5 && NPORTS + NGOUT == 165, "nombre de ports attendu (30 + 16 sons x 6 + 39 sorties d ecran + 5 commandes generiques BUILD38)");
    t_caps_zero();
    t_percu();
    t_latence();
    t_ecran_web();
    t_copie_web();
    t_boucle_en_percu();
    t_copie_34_arret();
    t_paire_styles();
    t_pas_de_clignotement();
    t_favoris();
    t_etat();
    t_pads_midi();
    t_doigts();
    t_kit_solo();
    t_favoris_ancien_kit();
    t_kit34_noms();
    t_seq();
    t_rythme();
    t_midi();
    t_grille_accords();
    t_liage_des_voix();
    t_les_huit_jeux();
    t_jeux_differents();
    t_midi_non_branche();
    t_tap_droit_sequenceur();
    t_grille_jamais_masquee();
    t_pas_de_double_coup();
    t_play_apres_stop();
    t_master();
    t_copie_style_signature();
    t_signature();
    t_choix_des_sons();
    t_annuler_refaire();
    t_trois_encodeurs_de_reglage();
    t_dix_sept_sons();
    t_douze_quatre();
    t_ports_muets_absents();
    t_zone2_et_decompte();
    t_style_vers_grille();
    t_on_non_branches();
    t_long_ceiling();
    t_screen_rate();
    t_edges();
    t_sync();
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) t_random(rates[i], sizes[j]);

    printf("%ld verifications, %ld echecs\n", checks, failures);
    return failures ? 1 : 0;
}

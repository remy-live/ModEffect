/* amp_block.h — a guitar amp and its cabinet, for MFX.
 *
 * HONEST ABOUT WHAT THIS IS. It is NOT a transcription of a real tone stack
 * circuit: my symbolic solution of that network was wrong when I checked its
 * response (no midrange scoop at all, which is impossible for that circuit),
 * so I threw it away rather than ship a formula I half remembered. What this
 * is instead: a voicing model whose response I compute and check against the
 * behaviour those amps are known for — a deep scoop around 400 Hz for the
 * blackface, a shallower and lower one for the Marshall, with the cabinet
 * doing most of the character above and below.
 *
 * It will sound like a good amp, not like one particular amp. Only a capture
 * does that.
 *
 * Chain: bright cap -> two soft stages with a coupling high pass between
 * them -> voicing (bass shelf, mid scoop, treble shelf) -> power stage with
 * sag -> cabinet. Everything per sample, so no block-rate split is needed.
 *
 * Uses only what mfx.c already provides: clampf, f_exp, f_tanh, Biquad,
 * bq_lpf, bq_peak, Hpf1, Lpf1, Sm.
 */
#ifndef AMP_BLOCK_H
#define AMP_BLOCK_H


#define AMP_MATCH_N 25                  /* correction bands, a third of an octave apart */
#define AMP_MATCH_Q 3.0f
#define AMP_XB_N 6                      /* free bands: frequency, width and gain all fitted */

typedef struct {
    float  fs;
    /* preamp */
    Hpf1   bright_hp;                /* the bright cap: what it lets past */
    Hpf1   couple1, couple2;         /* grid coupling between stages */
    Biquad stage_lp;                 /* each stage loses top end */
    Hpf1   dc;
    /* voicing */
    Biquad v_bass, v_mid, v_treble;
    /* power stage */
    float  sag_env, sag_att, sag_rel;
    /* noise gate: it listens to what ENTERS the amp and acts on what leaves,
       so a held note is never mistaken for hiss the amp itself makes */
    float  gate_env, gate_att, gate_rel, gate_thr, gate_g;
    /* how hard the player is hitting it: the amp answers to the guitar's own
       volume knob, which is what makes one playable by hand and not by foot */
    float  drv_env, drv_att, drv_rel;
    float  stage2;                   /* the second stage gives later than the first */
    int    kind;
    Biquad body;                     /* the acoustic voices work here */
    Biquad match[AMP_MATCH_N];       /* the fitted correction, if this voice has one */
    Biquad xb[AMP_XB_N];             /* and the narrow accidents it cannot follow */
    int    xb_on;
    int    match_idx[AMP_MATCH_N + AMP_XB_N], match_n;   /* only the bands that do something */
    int    match_on;
    float  res_f, res_g, res_q;      /* the speaker's resonance, which moves with level */
    float  res_cur;
    Biquad presence;
    /* cabinet */
    Biquad cab_res, cab_pres, cab_lp1, cab_lp2, cab_hp;
    /* smoothed knobs */
    Sm     pregain, level, master;
    float  drive_c, bright_c;
    /* cached settings */
    int    voice_c, cab_c;
    float  bass_c, mid_c, treble_c, pres_c;
} AmpBlock;

/* Butterworth pair for the cabinet's steep top-end cut */
#define AMP_Q1 0.54119610f
#define AMP_Q2 1.30656296f

/* Six voicings. The numbers are not guessed: tools/amp_response.py sweeps
   the block and prints what each one really does, and they were tuned there.
   What separates them is mostly where the midrange scoop sits and how deep
   it goes — that, and the cabinet. */
enum { AK_TUBE = 0, AK_SOLID, AK_ACOUSTIC };   /* how the block behaves, not just how it sounds */
typedef struct { const char *name; float f_mid, q_mid, scoop, f_bass, f_treb, drive, trim;
                 int cab, kind; float stage2; } AmpVoice;
static const AmpVoice AMP_VOICE[AMP_N] = {
    /*            name        mid    Q     scoop  bass  treble  drive  cab   */
    { "FENDER",   420.0f, 0.70f, 13.0f,  110.0f, 2600.0f, 1.00f, -9.1f, CAB_410, 0, 1.00f },
    { "MARSHALL", 560.0f, 0.55f,  7.0f,  140.0f, 2000.0f, 1.25f, -9.5f, CAB_412, 0, 1.15f },
    { "TWEED",    650.0f, 0.50f,  3.0f,  120.0f, 2200.0f, 1.45f, -7.1f, CAB_112, 0, 1.30f },
    { "AC30",     380.0f, 0.60f,  6.0f,  130.0f, 3200.0f, 1.15f, 8.0f, CAB_212, 0, 1.05f },
    { "JAZZ",     700.0f, 0.45f,  1.0f,  100.0f, 2800.0f, 0.70f, -8.4f, CAB_112, 0, 0.80f },
    { "RECTO",    480.0f, 0.85f, 16.0f,  150.0f, 1800.0f, 1.70f, -2.2f, CAB_412, 0, 1.45f },
    { "DELUXE",   450.0f, 0.65f, 10.0f,  120.0f, 2700.0f, 1.10f, 21.8f, CAB_112, 0, 1.00f },
    { "BASSMAN",  600.0f, 0.50f,  4.0f,  105.0f, 2400.0f, 1.35f, -8.0f, CAB_410, 0, 1.25f },
    { "HIWATT",   520.0f, 0.55f,  5.0f,  115.0f, 2500.0f, 0.85f, -11.7f, CAB_412, 0, 0.85f },
    { "ORANGE",   440.0f, 0.75f,  4.0f,  135.0f, 1900.0f, 1.40f, -6.9f, CAB_212, 0, 1.20f },
    /* three cleans, each a different idea of clean */
    { "STUDIO",   520.0f, 0.50f,  2.0f,  110.0f, 3000.0f, 0.55f,  -7.8f, CAB_212, AK_TUBE,  0.70f },
    { "JC",       600.0f, 0.40f,  0.0f,  120.0f, 3600.0f, 0.35f,  26.2f, CAB_212, AK_SOLID, 0.50f },
    { "WARM",    450.0f, 0.45f,  0.0f,   95.0f, 2200.0f, 0.45f,  -7.8f, CAB_112, AK_TUBE,  0.60f },
    /* three for an amplified acoustic: no cabinet, no tone stack, no clipping */
    { "PIEZO",   2000.0f, 2.20f, 12.0f,  180.0f, 4000.0f, 0.00f,  6.1f, CAB_OFF, AK_ACOUSTIC, 0.0f },
    { "ANTIFB", 105.0f, 6.00f, 18.0f,   60.0f, 4000.0f, 0.00f,  7.4f, CAB_OFF, AK_ACOUSTIC, 0.0f },
    { "BODY",    180.0f, 1.30f, -8.0f,   90.0f, 4000.0f, 0.00f,  -5.0f, CAB_OFF, AK_ACOUSTIC, 0.0f },
    /* Fitted on Rémy's own NAM captures — see tools/fit_nam.py. The voicing
       sets the gain structure; the MATCH bands below correct the response
       onto the capture's measured curve. */
    { "SUPER",    600.0f, 0.60f,  6.0f,  100.0f, 3000.0f, 1.00f, -1.6f, CAB_410, AK_TUBE, 1.00f },
    { "TWIN",     520.0f, 0.60f,  6.0f,  100.0f, 2600.0f, 0.80f, -15.1f, CAB_212, AK_TUBE, 0.80f },
    /* the softer twins: same voice, a good deal less drive — "un peu moins drive" */
    { "FENDER-", 420.0f, 0.70f, 13.0f, 110.0f, 2600.0f, 0.55f, -6.8f, CAB_410, 0, 0.80f },
    { "MARSHALL-", 560.0f, 0.55f, 7.0f, 140.0f, 2000.0f, 0.69f, -8.1f, CAB_412, 0, 0.92f },
    { "TWEED-", 650.0f, 0.50f, 3.0f, 120.0f, 2200.0f, 0.80f, -6.6f, CAB_112, 0, 1.04f },
    { "AC30-", 380.0f, 0.60f, 6.0f, 130.0f, 3200.0f, 0.63f, 12.9f, CAB_212, 0, 0.84f },
    { "JAZZ-", 700.0f, 0.45f, 1.0f, 100.0f, 2800.0f, 0.39f, -5.7f, CAB_112, 0, 0.64f },
    { "RECTO-", 480.0f, 0.85f, 16.0f, 150.0f, 1800.0f, 0.45f, -1.6f, CAB_412, 0, 1.16f },
    { "DELUXE-", 450.0f, 0.65f, 10.0f, 120.0f, 2700.0f, 0.61f, 24.3f, CAB_112, 0, 0.80f },
    { "BASSMAN-", 600.0f, 0.50f, 4.0f, 105.0f, 2400.0f, 0.74f, -7.3f, CAB_410, 0, 1.00f },
    { "HIWATT-", 520.0f, 0.55f, 5.0f, 115.0f, 2500.0f, 0.47f, -9.6f, CAB_412, 0, 0.68f },
    { "ORANGE-", 440.0f, 0.75f, 4.0f, 135.0f, 1900.0f, 0.77f, -6.1f, CAB_212, 0, 0.96f },
    { "STUDIO-", 520.0f, 0.50f, 2.0f, 110.0f, 3000.0f, 0.30f, -4.9f, CAB_212, AK_TUBE, 0.56f },
    { "JC-", 600.0f, 0.40f, 0.0f, 120.0f, 3600.0f, 0.19f, 30.0f, CAB_212, AK_SOLID, 0.40f },
    { "WARM-", 450.0f, 0.45f, 0.0f, 95.0f, 2200.0f, 0.25f, -5.4f, CAB_112, AK_TUBE, 0.48f },
    { "SUPER-", 600.0f, 0.60f, 6.0f, 100.0f, 3000.0f, 0.55f, 2.9f, CAB_410, AK_TUBE, 0.80f },
    { "TWIN-", 520.0f, 0.60f, 6.0f, 100.0f, 2600.0f, 0.44f, -13.3f, CAB_212, AK_TUBE, 0.64f },
};
/* Seven peaking bands after the cabinet, zero for every amp but the two fitted
   on captures: they carry what the voicing and the cabinet model cannot. */
/* Twenty-five bands, a third of an octave apart from 50 Hz to 12.7 kHz: fine
   enough to follow the bumps and notches a microphone in front of a real
   speaker leaves in a capture. Seven bands, a grid of fourteen points, missed
   the whole 5-7 kHz air of the Deluxe. */
static const float AMP_MATCH_F[AMP_MATCH_N] = {
      50.0f,   63.0f,   79.4f,  100.0f,  126.0f,  158.7f,  200.0f,  252.0f,  317.5f,
     400.0f,  504.0f,  635.0f,  800.0f, 1008.0f, 1270.0f, 1600.0f, 2016.0f, 2540.0f,
    3200.0f, 4032.0f, 5080.0f, 6400.0f, 8063.0f, 10159.0f, 12800.0f };
/* Up to six free bands per fitted amp, placed by the fit where the capture has
   a narrow notch or a steep edge that third-octave bands are too wide for.
   { frequency Hz, Q, gain dB } — a zero gain means unused. */
static float AMP_XB[AMP_N][AMP_XB_N][3] = {
    [AMP_AC30] = { { 45.0f, 3.0f, -21.09f }, { 10916.0f, 12.0f, -11.21f }, { 580.0f, 12.0f, -8.68f }, { 8216.9f, 5.0f, -8.57f }, { 1125.2f, 12.0f, -6.76f }, { 9929.9f, 12.0f, 5.37f } },
    [AMP_AC30_S] = { { 45.0f, 3.0f, -21.09f }, { 10916.0f, 12.0f, -11.21f }, { 580.0f, 12.0f, -8.68f }, { 8216.9f, 5.0f, -8.57f }, { 1125.2f, 12.0f, -6.76f }, { 9929.9f, 12.0f, 5.37f } },
    [AMP_DELUXE] = { { 4655.9f, 12.0f, -11.20f }, { 45.0f, 8.0f, -10.17f }, { 10916.0f, 12.0f, -10.10f }, { 6799.4f, 8.0f, -7.30f }, { 1125.2f, 1.5f, -5.44f }, { 2900.1f, 5.0f, -5.62f } },
    [AMP_DELUXE_S] = { { 4655.9f, 12.0f, -11.20f }, { 45.0f, 8.0f, -10.17f }, { 10916.0f, 12.0f, -10.10f }, { 6799.4f, 8.0f, -7.30f }, { 1125.2f, 1.5f, -5.44f }, { 2900.1f, 5.0f, -5.62f } },
    [AMP_JC] = { { 10916.0f, 12.0f, -14.01f }, { 7474.6f, 12.0f, -10.24f }, { 9929.9f, 8.0f, 6.89f }, { 847.0f, 12.0f, -6.08f }, { 45.0f, 12.0f, -5.71f }, { 1494.8f, 5.0f, -3.88f } },
    [AMP_JC_S] = { { 10916.0f, 12.0f, -14.01f }, { 7474.6f, 12.0f, -10.24f }, { 9929.9f, 8.0f, 6.89f }, { 847.0f, 12.0f, -6.08f }, { 45.0f, 12.0f, -5.71f }, { 1494.8f, 5.0f, -3.88f } },
    [AMP_SUPER] = { { 4655.9f, 12.0f, -4.49f }, { 10916.0f, 12.0f, -3.92f }, { 9929.9f, 12.0f, 2.70f }, { 5626.5f, 8.0f, 2.67f }, { 3504.7f, 12.0f, 2.22f }, { 3188.1f, 12.0f, -1.94f } },
    [AMP_SUPER_S] = { { 4655.9f, 12.0f, -4.49f }, { 10916.0f, 12.0f, -3.92f }, { 9929.9f, 12.0f, 2.70f }, { 5626.5f, 8.0f, 2.67f }, { 3504.7f, 12.0f, 2.22f }, { 3188.1f, 12.0f, -1.94f } },
    [AMP_TWIN] = { { 10916.0f, 12.0f, -10.70f }, { 45.0f, 12.0f, 8.58f }, { 9929.9f, 8.0f, 8.63f }, { 12000.0f, 12.0f, 3.77f }, { 3852.7f, 1.5f, 3.61f }, { 3504.7f, 12.0f, -4.53f } },
    [AMP_TWIN_S] = { { 10916.0f, 12.0f, -10.70f }, { 45.0f, 12.0f, 8.58f }, { 9929.9f, 8.0f, 8.63f }, { 12000.0f, 12.0f, 3.77f }, { 3852.7f, 1.5f, 3.61f }, { 3504.7f, 12.0f, -4.53f } },
};

static float AMP_MATCH[AMP_N][AMP_MATCH_N] = {       /* dB, fitted by tools/nam/fit_fine.py */
    [AMP_AC30] = { -18.94f, -8.25f, -10.22f, -5.59f, -4.81f, -4.39f, -5.39f, -4.39f, -5.97f, -4.42f, -12.10f, -0.02f, -15.35f, -6.06f, -6.41f, -16.03f, -5.13f, -7.67f, -6.00f, -5.58f, -1.40f, 9.77f, -20.00f, -4.88f, -5.18f },
    [AMP_AC30_S] = { -18.94f, -8.25f, -10.22f, -5.59f, -4.81f, -4.39f, -5.39f, -4.39f, -5.97f, -4.42f, -12.10f, -0.02f, -15.35f, -6.06f, -6.41f, -16.03f, -5.13f, -7.67f, -6.00f, -5.58f, -1.40f, 9.77f, -20.00f, -4.88f, -5.18f },
    [AMP_DELUXE] = { -19.50f, -8.89f, -7.71f, -11.68f, -10.52f, -13.76f, -9.11f, -10.17f, -10.42f, -13.71f, -8.20f, -13.48f, -9.89f, -9.59f, -6.98f, -14.39f, -9.65f, -7.13f, -10.77f, -20.00f, -6.78f, -9.38f, -15.08f, -3.14f, -17.82f },
    [AMP_DELUXE_S] = { -19.50f, -8.89f, -7.71f, -11.68f, -10.52f, -13.76f, -9.11f, -10.17f, -10.42f, -13.71f, -8.20f, -13.48f, -9.89f, -9.59f, -6.98f, -14.39f, -9.65f, -7.13f, -10.77f, -20.00f, -6.78f, -9.38f, -15.08f, -3.14f, -17.82f },
    [AMP_JC] = { -10.24f, -2.96f, -4.13f, -8.06f, -7.03f, -8.14f, -8.30f, -5.46f, -9.33f, -9.29f, -10.92f, -7.26f, -14.97f, -7.77f, -10.71f, -7.48f, -7.85f, -17.36f, -6.36f, -6.08f, -6.14f, 9.33f, -2.87f, 13.20f, -5.12f },
    [AMP_JC_S] = { -10.24f, -2.96f, -4.13f, -8.06f, -7.03f, -8.14f, -8.30f, -5.46f, -9.33f, -9.29f, -10.92f, -7.26f, -14.97f, -7.77f, -10.71f, -7.48f, -7.85f, -17.36f, -6.36f, -6.08f, -6.14f, 9.33f, -2.87f, 13.20f, -5.12f },
    [AMP_SUPER] = { -0.30f, 7.25f, 6.94f, -5.14f, -0.72f, -1.50f, -3.63f, -0.40f, -0.48f, -0.98f, -3.60f, 0.75f, -3.35f, 0.06f, -5.06f, -3.80f, -1.30f, 2.57f, -0.20f, -2.30f, 3.91f, -10.37f, -9.43f, -14.05f, -20.00f },
    [AMP_SUPER_S] = { -0.30f, 7.25f, 6.94f, -5.14f, -0.72f, -1.50f, -3.63f, -0.40f, -0.48f, -0.98f, -3.60f, 0.75f, -3.35f, 0.06f, -5.06f, -3.80f, -1.30f, 2.57f, -0.20f, -2.30f, 3.91f, -10.37f, -9.43f, -14.05f, -20.00f },
    [AMP_TWIN] = { 20.00f, 10.69f, 7.03f, 2.29f, 5.08f, 1.55f, 0.77f, 9.30f, -1.53f, 1.91f, -3.64f, 0.47f, 1.38f, 1.46f, -1.10f, 0.58f, 5.76f, 1.11f, 3.59f, -1.10f, 3.37f, 2.52f, -20.00f, 10.12f, -19.58f },
    [AMP_TWIN_S] = { 20.00f, 10.69f, 7.03f, 2.29f, 5.08f, 1.55f, 0.77f, 9.30f, -1.53f, 1.91f, -3.64f, 0.47f, 1.38f, 1.46f, -1.10f, 0.58f, 5.76f, 1.11f, 3.59f, -1.10f, 3.37f, 2.52f, -20.00f, 10.12f, -19.58f },
};

static const char *amp_voice_name(int v) { return AMP_VOICE[v < 0 || v >= AMP_N ? 0 : v].name; }
/* The same name for a footswitch, which holds seven characters: MARSHALL and
   ANTILARS are eight. Encoders show eight, so they keep the full name. */
static const char *amp_foot_name(int v)
{
    static const char *const SHORT[AMP_N] = {
        "FENDER","MARSHAL","TWEED","AC30","JAZZ","RECTO","DELUXE","BASSMAN",
        "HIWATT","ORANGE","STUDIO","JC","WARM","PIEZO","ANTIFB","BODY",
        "SUPER","TWIN",
        "FENDER-","MARSHA-","TWEED-","AC30-","JAZZ-","RECTO-","DELUXE-","BASSMA-","HIWATT-","ORANGE-","STUDIO-","JC-","WARM-","SUPER-","TWIN-" };
    return SHORT[v < 0 || v >= AMP_N ? 0 : v];
}

static void amp_voice_set(AmpBlock *a, int voice, float bass, float mid, float treble)
{
    if (voice < 0 || voice >= AMP_N) voice = 0;
    const AmpVoice *v = &AMP_VOICE[voice];
    a->kind = v->kind;
    a->stage2 = v->stage2;
    if (v->kind == AK_ACOUSTIC) {
        /* an acoustic amp does the opposite of an electric one: it colours as
           little as possible and fixes one thing. Mid is the frequency it
           aims at, bass the depth, treble stays out of the way. */
        const float f = v->f_mid * (0.55f + 0.9f * mid);
        const float depth = 3.0f + 21.0f * bass;
        bq_peak(&a->body, clampf(f, 40.0f, 6000.0f), a->fs, v->q_mid,
                v->scoop > 0.0f ? -depth : depth);
        bq_peak(&a->v_mid, 1000.0f, a->fs, 0.7f, 0.0f);      /* neutral */
        bq_peak(&a->v_bass, 120.0f, a->fs, 0.7f, 0.0f);
        bq_peak(&a->v_treble, 3000.0f, a->fs, 0.7f, 0.0f);
        a->drive_c = 0.0f;
        return;
    }
    bq_peak(&a->v_mid, v->f_mid, a->fs, v->q_mid, -v->scoop * (1.0f - mid) + 3.0f * mid);
    bq_peak(&a->v_bass, v->f_bass, a->fs, 0.60f, -4.0f + 16.0f * bass);
    bq_peak(&a->v_treble, v->f_treb, a->fs, 0.70f, -7.0f + 14.0f * treble);
    a->drive_c = v->drive;
    bq_peak(&a->body, 1000.0f, a->fs, 0.7f, 0.0f);
    a->match_on = 0;
    for (int k = 0; k < AMP_MATCH_N; ++k) {
        bq_peak(&a->match[k], AMP_MATCH_F[k], a->fs, AMP_MATCH_Q, AMP_MATCH[voice][k]);
        if (AMP_MATCH[voice][k] > 0.05f || AMP_MATCH[voice][k] < -0.05f) a->match_on = 1;
    }
    a->xb_on = 0;
    for (int k = 0; k < AMP_XB_N; ++k) {
        const float *x = AMP_XB[voice][k];
        const float f = x[0] > 20.0f ? x[0] : 1000.0f, q = x[1] > 0.3f ? x[1] : 1.0f;
        bq_peak(&a->xb[k], clampf(f, 20.0f, 0.45f * a->fs), a->fs, q, x[2]);
        if (x[2] > 0.05f || x[2] < -0.05f) a->xb_on = 1;
    }
    a->match_n = 0;
    for (int k = 0; k < AMP_MATCH_N; ++k)
        if (AMP_MATCH[voice][k] > 0.3f || AMP_MATCH[voice][k] < -0.3f) a->match_idx[a->match_n++] = k;
    for (int k = 0; k < AMP_XB_N; ++k)
        if (AMP_XB[voice][k][2] > 0.3f || AMP_XB[voice][k][2] < -0.3f) a->match_idx[a->match_n++] = AMP_MATCH_N + k;
}

static const char *const AMP_CAB_NAME[CAB_N] = { "4X10", "4X12", "1X12", "2X12", "OFF" };

static void amp_cab(AmpBlock *a, int cab)
{
    float res_f, res_q, res_g, pres_f, pres_q, pres_g, lp;
    switch (cab) {
    case CAB_412: res_f =  95.0f; res_q = 1.20f; res_g = 9.0f; pres_f = 2300.0f; pres_q = 1.10f; pres_g = 3.0f; lp = 4200.0f; break;
    case CAB_112: res_f = 125.0f; res_q = 0.90f; res_g = 6.0f; pres_f = 2800.0f; pres_q = 0.90f; pres_g = 3.5f; lp = 5000.0f; break;
    case CAB_212: res_f = 105.0f; res_q = 1.05f; res_g = 7.5f; pres_f = 2600.0f; pres_q = 1.00f; pres_g = 3.0f; lp = 4700.0f; break;
    default:      res_f = 115.0f; res_q = 1.00f; res_g = 8.0f; pres_f = 3100.0f; pres_q = 1.00f; pres_g = 2.5f; lp = 5400.0f; break;
    }
    a->res_f = res_f; a->res_q = res_q; a->res_g = res_g;
    a->res_cur = -100.0f;                 /* force the first write */
    bq_peak(&a->cab_res, res_f, a->fs, res_q, res_g);
    bq_peak(&a->cab_pres, pres_f, a->fs, pres_q, pres_g);
    bq_lpf(&a->cab_lp1, lp, a->fs, AMP_Q1);
    bq_lpf(&a->cab_lp2, lp, a->fs, AMP_Q2);
    bq_peak(&a->cab_hp, 55.0f, a->fs, 0.60f, -7.0f);
}

static void amp_init(AmpBlock *a, float fs)
{
    memset(a, 0, sizeof(*a));
    a->fs = fs;
    hp1_set(&a->bright_hp, 720.0f, fs);
    hp1_set(&a->couple1, 32.0f, fs);
    hp1_set(&a->couple2, 42.0f, fs);
    hp1_set(&a->dc, 12.0f, fs);
    bq_lpf(&a->stage_lp, 8500.0f, fs, 0.7071f);
    a->drv_att = 1.0f - f_exp(-1.0f / (0.010f * fs));
    a->drv_rel = 1.0f - f_exp(-1.0f / (0.250f * fs));
    a->stage2 = 1.0f; a->kind = AK_TUBE;
    a->gate_att = 1.0f - f_exp(-1.0f / (0.002f * fs));
    a->gate_rel = 1.0f - f_exp(-1.0f / (0.080f * fs));
    a->gate_g = 1.0f;
    a->gate_thr = 0.0f;                 /* 0 = open, never gates */
    a->sag_att = 1.0f - f_exp(-1.0f / (0.004f * fs));
    a->sag_rel = 1.0f - f_exp(-1.0f / (0.110f * fs));
    sm_init(&a->pregain, fs, 1.0f);
    sm_init(&a->level, fs, 1.0f);
    sm_init(&a->master, fs, 1.0f);
    a->drive_c = 1.0f; a->bright_c = 0.55f;
    a->voice_c = -1; a->cab_c = -1;
    a->bass_c = a->mid_c = a->treble_c = a->pres_c = -1.0f;
    amp_voice_set(a, AMP_FENDER, 0.5f, 0.5f, 0.5f);
    amp_cab(a, CAB_410);
    bq_peak(&a->presence, 3400.0f, fs, 0.80f, 0.0f);
}

/* called once per block, not per sample */
static void amp_update(AmpBlock *a, int voice, int cab, float gain,
                       float bass, float mid, float treble, float presence, float level_db,
                       float master, float bright, float gate)
{
    /* 0 = off; otherwise -70 dB to -30 dB of input level */
    /* gate in dB since BUILD47: -80 is OFF, otherwise the threshold itself */
    a->gate_thr = gate <= -79.5f ? 0.0f : db2gain(clampf(gate, -80.0f, -20.0f));
    a->bright_c = clampf(bright, 0.0f, 1.0f);
    /* the output stage is what "edge of breakup" really is: a preamp barely
       into it, pushed through a power stage that is starting to give */
    a->master.tgt = db2gain(-6.0f + 20.0f * clampf(master, 0.0f, 1.0f));
    if (voice != a->voice_c || bass != a->bass_c || mid != a->mid_c || treble != a->treble_c) {
        a->voice_c = voice; a->bass_c = bass; a->mid_c = mid; a->treble_c = treble;
        amp_voice_set(a, voice, bass, mid, treble);
    }
    if (cab != a->cab_c) { a->cab_c = cab; amp_cab(a, cab); }
    if (presence != a->pres_c) {
        a->pres_c = presence;
        bq_peak(&a->presence, 3400.0f, a->fs, 0.80f, 9.0f * presence);
    }
    /* 8 dB of clean headroom at gain 0, 44 dB wide open */
    /* +8 dB before the first stage, even at gain zero, meant every amp was
       already into it. Starting lower and travelling less puts "edge of
       breakup" back where the knob says it is. */
    a->pregain.tgt = db2gain(3.0f + 30.0f * clampf(gain, 0.0f, 1.0f) * a->drive_c);
    /* keep the level roughly steady as the gain opens up, then obey level */
    /* each voicing is trimmed so it comes out level with the bare chain at
       its own default settings — measured, not guessed (see the level bench) */
    a->level.tgt = db2gain(clampf(level_db, -24.0f, 12.0f)
                           - (6.0f + 20.0f * clampf(gain, 0.0f, 1.0f))
                           + AMP_VOICE[voice < 0 || voice >= AMP_N ? 0 : voice].trim);
}

static inline float amp_run(AmpBlock *a, float x)
{
    /* the gate reads the amp's INPUT: a gate listening to its own output
       could not tell a sustained note from the hiss it is amplifying */
    float gv = 1.0f;
    if (a->gate_thr > 0.0f) {
        const float ax = x < 0.0f ? -x : x;
        a->gate_env += (ax > a->gate_env ? a->gate_att : a->gate_rel) * (ax - a->gate_env);
        float want = a->gate_env >= a->gate_thr ? 1.0f
                   : (a->gate_env <= a->gate_thr * 0.5f ? 0.0f
                      : (a->gate_env - a->gate_thr * 0.5f) / (a->gate_thr * 0.5f));
        /* open fast, close gently, so a dying note is let go of, not cut */
        a->gate_g += (want > a->gate_g ? 0.02f : 0.0009f) * (want - a->gate_g);
        gv = a->gate_g * a->gate_g;
    }
    /* How hard the guitar is hitting the amp. A real bright cap passes a
       FIXED amount of treble, so the quieter you play the larger its share —
       that, plus the stages easing off, is why an amp cleans up and brightens
       when you roll the guitar's volume back. Before this, backing off only
       made it quieter. */
    {
        const float ax = x < 0.0f ? -x : x;
        a->drv_env += (ax > a->drv_env ? a->drv_att : a->drv_rel) * (ax - a->drv_env);
    }
    const float hit = clampf(a->drv_env * 8.0f, 0.0f, 1.0f);      /* 0 soft .. 1 dug in */
    /* no bright cap on an acoustic voicing: it would tilt the whole thing
       and the one thing these must be is transparent */
    if (a->kind != AK_ACOUSTIC) {
        const float bright_now = a->bright_c * (1.0f + 1.2f * (1.0f - hit));
        x += bright_now * hp1_run(&a->bright_hp, x);
    }

    const float g = sm_run(&a->pregain);
    float u = x * g;

    /* sag: the supply gives way on a hit and comes back */
    float m = u < 0.0f ? -u : u;
    if (m > 6.0f) m = 6.0f;
    a->sag_env += (m > a->sag_env ? a->sag_att : a->sag_rel) * (m - a->sag_env);
    const float sag = a->sag_env * 0.16f;

    if (a->kind == AK_ACOUSTIC) {
        /* nothing clips here, and there is no tone stack: an acoustic amp
           must stay out of the way and fix one thing */
        u = hp1_run(&a->couple1, u);
        u = bq_run(&a->body, u);
        u = hp1_run(&a->dc, u);
        u = bq_run(&a->presence, u);
        return u * sm_run(&a->master) * sm_run(&a->level) * gv;
    }

    /* first stage: gentle, asymmetric (a valve clips one way sooner) */
    u = hp1_run(&a->couple1, u);
    u = f_tanh(u * (1.0f - 0.20f * sag) + 0.11f);
    u = bq_run(&a->stage_lp, u);

    /* Second stage, set LATER than the first and by a different amount per
       amp: when both gave way together the gain knob went from clean to
       mush in a quarter turn. A transistor amp stays clean then clips hard,
       which is the whole difference. */
    u = hp1_run(&a->couple2, u);
    if (a->kind == AK_SOLID) {
        const float d = 1.2f * a->stage2 * u;
        u = d > 1.0f ? 1.0f : (d < -1.0f ? -1.0f : d - 0.22f * d * d * d);
    } else {
        u = f_tanh(1.7f * a->stage2 * u + 0.06f);
    }
    u = hp1_run(&a->dc, u);

    /* voicing */
    u = bq_run(&a->v_bass, u);
    u = bq_run(&a->v_mid, u);
    u = bq_run(&a->v_treble, u);

    /* power stage: compresses and gives way, presence lives here */
    u = f_tanh(u * sm_run(&a->master) * (1.0f - 0.25f * sag));
    u = bq_run(&a->presence, u);

    /* Cabinet. The cone loads up as it is driven, so the resonance softens
       and drops a little — part of what "breathing" means on a pushed amp.
       Recomputed only when it has really moved, never per sample. */
    if (a->cab_c != CAB_OFF) {
        const float want = a->res_g - 2.5f * hit;
        if (want > a->res_cur + 0.25f || want < a->res_cur - 0.25f) {
            a->res_cur = want;
            bq_peak(&a->cab_res, a->res_f * (1.0f - 0.06f * hit), a->fs,
                    a->res_q * (1.0f - 0.25f * hit), want);
        }
        u = bq_run(&a->cab_hp, u);
        u = bq_run(&a->cab_res, u);
        u = bq_run(&a->cab_pres, u);
        u = bq_run(&a->cab_lp2, bq_run(&a->cab_lp1, u));
    }
    /* only the bands with a real gain run: a band at a fraction of a dB costs
       the same five multiplies as one at twelve */
    for (int n = 0; n < a->match_n; ++n) {
        const int k = a->match_idx[n];
        u = bq_run(k < AMP_MATCH_N ? &a->match[k] : &a->xb[k - AMP_MATCH_N], u);
    }
    return u * sm_run(&a->level) * gv;
}

#endif

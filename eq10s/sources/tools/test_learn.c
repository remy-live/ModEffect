/* test_learn -- LEARN: the equaliser listens for thirty seconds of sound, proposes a curve, and lets the
   hand compare BEFORE and AFTER. Same fake host as test_eq10s.c (eq-harness.h); built for both editions
   (with -DEQ_FEET=0 -DEQ_ID='"eq10sub"' for the one without feet).

   What is played is ten sines, one at the centre of each band, each as loud as the test wants that band:
   the spectrum heard is then known exactly.
   With EQ_SHOTS=dir the screens are left there as .pbm. */
#include "eq-harness.h"

static double ph[N_BANDS];
/* secs of sound whose bands sit at shape[] dB (NULL: silence), on input 1 */
static void play(double secs, const float* shape)
{
    for (int n = (int)(secs * 48000.0 / 128.0); n > 0; --n) {
        for (int i = 0; i < 128; ++i) {
            double v = 0.0;
            if (shape) for (int b = 0; b < N_BANDS; ++b) {
                v += 0.05 * pow(10.0, shape[b] / 20.0) * sin(ph[b]);
                ph[b] += 2.0 * M_PI * band_freq[b] / 48000.0;
            }
            a_in[i] = (float)v; b_in[i] = 0.f;
        }
        D->run(H_, 128);
    }
}
static double out_db(const float* shape)        /* the level that comes out, over a second */
{
    double e = 0.0; int n = 0;
    for (int k = 0; k < 375; ++k) { play(128.0 / 48000.0, shape); for (int i = 0; i < 128; ++i) { e += (double)a_out[i] * a_out[i]; ++n; } }
    return 10.0 * log10(e / n + 1e-30);
}
static void shot(const char* name)
{
    const char* dir = getenv("EQ_SHOTS"); char path[256]; FILE* f;
    if (!dir) return;
    snprintf(path, sizeof path, "%s/%s.pbm", dir, name);
    f = fopen(path, "wb"); if (!f) return;
    fprintf(f, "P4\n128 64\n"); fwrite(S()->cw.cur, 1, 16 * 64, f); fclose(f);
}
static void full_screen(void)
{
    ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), 128, 64, ALABS_HMI_PixelFormat_Mono1 };
    widget_notif.widget_hidden(H_, (ALABS_HMI_Widget)0x1);
    widget_notif.widget_shown(H_, "screen", (ALABS_HMI_Widget)0x2, &area);
}
static int same_curve(const Curve* a, const Curve* b) { return !memcmp(a, b, sizeof *a); }

int main(void)
{
    float boomy[N_BANDS], odd[N_BANDS];
    const float* guitar = learn_target[TGT_GUITAR];
    mkdir("/tmp/eq10s-bench", 0755);
    remove("/tmp/eq10s-bench/" EQ_ID "-memories.bin"); remove("/tmp/eq10s-bench/" EQ_ID "-ref.bin");
    for (int b = 0; b < N_BANDS; ++b) { boomy[b] = guitar[b]; odd[b] = (b % 2) ? -6.f : -14.f; }
    boomy[3] += 8.f;                                   /* far too much 250 Hz */
    boomy[7] -= 6.f;                                   /* not enough 4 kHz */

    puts("== a sound that already has the target's shape is left alone");
    defaults(); open_plugin(1, 1, 48000); full_screen();
    go_to(POS_LEARN);
    CHECK(S()->learn.stage == LEARN_IDLE && S()->learn.target == TGT_GUITAR, "LEARN is a stop; arriving starts nothing");
    blocks(40); shot("1-ready");
    turn(3, 1);
    CHECK(S()->learn.stage == LEARN_LISTEN, "encoder 3: it listens");
    play(29.0, guitar);
    CHECK(S()->learn.stage == LEARN_LISTEN, "still listening at 29 s");
    play(1.2, guitar);
    CHECK(S()->learn.stage == LEARN_COMPARE && S()->learn.side == 1, "thirty seconds heard: the proposal plays, to be compared");
    { float worst = 0.f; for (int b = 1; b < N_BANDS; ++b) if (fabsf(S()->learn.after.gain_db[b]) > worst) worst = fabsf(S()->learn.after.gain_db[b]);
      CHECK(worst <= 0.8f, "and it is as good as flat (%.1f dB at most)", worst); }
    turn(3, 1);
    close_plugin();

    puts("== too much of one band, too little of another");
    defaults(); open_plugin(1, 1, 48000); full_screen();
    go_to(2); turn(2, 20);                            /* the player's own curve: +2 dB at 125 Hz */
    { const Curve mine = S()->live[0];
      const double lvl_before = out_db(boomy);
      go_to(POS_LEARN); turn(3, 1);
      play(10.0, boomy); blocks(2); shot("2-listening");
      CHECK(S()->learn.level[3] > S()->learn.level[2] + 7.f, "it hears the 250 Hz standing out (%.1f dB over 125 Hz, the target wants 3)", S()->learn.level[3] - S()->learn.level[2]);
      { float dev[N_BANDS]; learn_deviation(&S()->learn, guitar, dev);
        CHECK(dev[3] > 5.f && dev[7] < -4.f, "against the target: +%.1f dB at 250 Hz, %.1f dB at 4 kHz", dev[3], dev[7]); }
      turn(1, 3);
      CHECK(S()->pos == POS_LEARN, "encoder 1 is held while it listens");
      play(8.0, NULL);
      CHECK(S()->learn.stage == LEARN_LISTEN && S()->learn.waiting && S()->learn.heard_s < 12.0, "a silence does not count: %.1f s heard after 18 s of clock", S()->learn.heard_s);
      blocks(2); shot("3-waiting");
      play(20.5, boomy);
      CHECK(S()->learn.stage == LEARN_COMPARE, "thirty seconds of sound: the proposal");
      { const Curve* a = &S()->learn.after;
        /* the curve is read by its shape: the whole of it is shifted so that it is as loud as BEFORE */
        CHECK(a->gain_db[3] - a->gain_db[5] < -3.5f, "250 Hz comes down against 1 kHz, which was right (%.1f dB)", a->gain_db[3] - a->gain_db[5]);
        CHECK(a->gain_db[7] - a->gain_db[5] > 2.5f, "4 kHz comes up against it (+%.1f dB)", a->gain_db[7] - a->gain_db[5]);
        CHECK(fabsf(a->gain_db[5] - a->gain_db[1]) < 1.f && fabsf(a->gain_db[5] - a->gain_db[9]) < 1.f, "the bands that were right stay together (63 Hz %.1f, 1 kHz %.1f, 16 kHz %.1f)", a->gain_db[1], a->gain_db[5], a->gain_db[9]);
        { int in = 1; for (int b = 0; b < N_BANDS; ++b) if (a->gain_db[b] > GAIN_MAX || a->gain_db[b] < GAIN_MIN) in = 0;
          CHECK(in, "and every gain is one the equaliser can hold"); }
        CHECK(same_curve(&S()->live[0], a), "the proposal is what plays");
        CHECK(same_curve(&S()->learn.before, &mine), "and the curve it replaces is kept aside"); }
      blocks(40); shot("4-after");
      { const double lvl_after = out_db(boomy);
        CHECK(fabs(lvl_after - lvl_before) < 1.0, "BEFORE and AFTER come out at the same level (%.1f and %.1f dB): only the tone is compared", lvl_before, lvl_after); }
      turn(2, -1);
      CHECK(S()->learn.side == 0 && same_curve(&S()->live[0], &mine), "encoder 2 to the left: BEFORE plays again");
      blocks(40); shot("5-before");
      turn(1, 2);
      CHECK(S()->pos == POS_LEARN, "encoder 1 is held while comparing");
      turn(2, 1);
      CHECK(S()->learn.side == 1 && same_curve(&S()->live[0], &S()->learn.after), "to the right: AFTER");
      turn(3, 1);
      CHECK(S()->learn.stage == LEARN_IDLE && same_curve(&S()->live[0], &S()->learn.after), "encoder 3 keeps what is heard: AFTER stays");
      CHECK(ports[PORT_GAIN1_0 + 3] == S()->live[0].gain_db[3], "and the host has it (the pedalboard will save it)");
      turn(1, -1);
      CHECK(S()->pos == POS_LINK, "encoder 1 is free again");

      go_to(POS_LEARN); turn(3, 1); play(30.5, boomy);
      { const Curve was = S()->learn.before;
        turn(2, -1); turn(3, 1);
        CHECK(S()->learn.stage == LEARN_IDLE && same_curve(&S()->live[0], &was), "kept on BEFORE: nothing has changed"); }
      turn(3, 1); play(5.0, boomy);
      { const Curve was = S()->live[0];
        turn(3, 1);
        CHECK(S()->learn.stage == LEARN_IDLE && same_curve(&S()->live[0], &was), "STOP while listening: nothing has changed"); } }
    close_plugin();

    puts("== MY REF: a sound of one's own as the target");
    defaults(); open_plugin(1, 1, 48000); full_screen();
    go_to(POS_LEARN); turn(2, 2);
    CHECK(S()->learn.target == TGT_MINE, "encoder 2 chooses the target");
    blocks(40); shot("6-no-ref");
    turn(3, 1);
    CHECK(S()->learn.stage == LEARN_IDLE, "no reference yet: it does not start");
    turn(2, 1); turn(3, 1);
    CHECK(S()->learn.target == TGT_SET && S()->learn.stage == LEARN_LISTEN, "SET REF listens the same way");
    play(30.5, odd);
    CHECK(S()->learn.stage == LEARN_IDLE && S()->ref.have[0] && !S()->ref.have[1], "and keeps what it heard as input 1's reference");
    CHECK(S()->live[0].gain_db[3] == 0.f, "without touching the curve");
    CHECK(S()->learn.target == TGT_MINE, "MY REF is now the target in hand");
    { FILE* f = fopen("/tmp/eq10s-bench/" EQ_ID "-ref.bin", "rb"); CHECK(f != NULL, "it is written to a file of its own"); if (f) fclose(f); }
    blocks(40); shot("7-my-ref");
    turn(3, 1); play(30.5, odd);
    { float worst = 0.f; for (int b = 0; b < N_BANDS; ++b) if (fabsf(S()->learn.after.gain_db[b]) > worst) worst = fabsf(S()->learn.after.gain_db[b]);
      CHECK(S()->learn.stage == LEARN_COMPARE && worst <= 0.3f, "the same sound again: nothing to correct (%.1f dB at most)", worst); }
    turn(3, 1);
    turn(3, 1); play(30.5, guitar);
    CHECK(S()->learn.after.gain_db[9] - S()->learn.after.gain_db[2] > 5.f, "another sound is brought towards it (16 kHz %.1f dB over 125 Hz: the reference had more top)", S()->learn.after.gain_db[9] - S()->learn.after.gain_db[2]);
    turn(3, 1);
    close_plugin();
    defaults(); open_plugin(0, 0, 48000);
    CHECK(S()->ref.have[0] == 1, "the reference is there at the next start");
    close_plugin();
    remove("/tmp/eq10s-bench/" EQ_ID "-ref.bin"); remove("/tmp/eq10s-bench/" EQ_ID "-memories.bin");

    printf("\n%s (%d failures)\n", fails ? "BENCH FAILED" : "BENCH PASSED", fails);
    return fails ? 1 : 0;
}

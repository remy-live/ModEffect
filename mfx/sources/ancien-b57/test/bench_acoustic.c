/* MFX Acoustic: the same engine compiled with -DMFX_ACOUSTIC. These checks
   cover what differs from MFX; the shared engine is covered by bench.c. */
#define main bench_main
#include "bench.c"
#undef main

static void walk_never_meets_fuzz(void)
{
    setup(48000); assign_all(1);
    int met = 0;
    for (int k = 0; k < 2 * N_SLOT; ++k) {
        press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(250, 0, 0);
        if (plug->sel == FX_FUZZ) met = 1;
    }
    CHECK(!met, "NAV never stops on the fuzz");
    for (int s = 1; s <= N_SLOT; ++s) { ctl[P_SELECT] = s; run_ms(300, 0, 0); if (plug->sel == FX_FUZZ) met = 1; }
    CHECK(!met, "nor does SELECT");
    /* and no switch can bring it back */
    tap(P_FUZZ_ON, 60); run_ms(300, 0, 0);
    tap(P_CHON_FUZZ, 60); run_ms(300, 0, 0);
    CHECK(!plug->fx_live[FX_FUZZ] && !plug->fx_on[FX_FUZZ], "the fuzz cannot be switched on or put back");
    teardown();
}

static void names_and_preamp(void)
{
    setup(48000); assign_all(1);
    CHECK(plug->amp_on && plug->amp_cur == AMP_PIEZO, "the preamp is on, on PIEZO (%d)", plug->amp_cur);
    ctl[P_SELECT] = 5; run_ms(1200, 0, 0);
    CHECK(!strcmp(surf[D_NAV].label, "COMP"), "the solo is called COMP ('%s')", surf[D_NAV].label);
    ctl[P_SELECT] = 8; run_ms(1200, 0, 0);
    CHECK(!strcmp(surf[D_ENC1].label, "DEPTH") && !strcmp(surf[D_ENC2].label, "FREQ") && !strcmp(surf[D_ENC3].label, "LEVEL"),
          "the preamp's knobs ('%s' '%s' '%s')", surf[D_ENC1].label, surf[D_ENC2].label, surf[D_ENC3].label);
    /* the model walk: three treatments, round and round */
    press(P_VALIDATE); run_ms(1000, 0, 0); release(P_VALIDATE); run_ms(500, 0, 0);
    int seen[3] = { 0 }, ok = 1;
    for (int k = 0; k < 6; ++k) {
        tap(P_VALIDATE, 60); run_ms(400, 0, 0);
        const int v = plug->amp_cur;
        if (v == AMP_PIEZO) seen[0] = 1; else if (v == AMP_ANTILARS) seen[1] = 1; else if (v == AMP_CORPS) seen[2] = 1; else ok = 0;
    }
    CHECK(ok && seen[0] && seen[1] && seen[2], "only PIEZO, ANTIFB and BODY, each one met");
    tap(P_NAV, 60); run_ms(400, 0, 0);
    teardown();
}

static void everything_on(void)
{
    /* every block on, a strummed chord at three strengths: sound, no NaN, no runaway */
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    const int fx[] = { FX_SOLO, FX_DRIVE, FX_OCTAVE, FX_CHORUS, FX_TREM, FX_DELAY };
    for (unsigned k = 0; k < sizeof fx / sizeof fx[0]; ++k) set_fx(plug, fx[k], true);
    plug->rev_on = true;
    run_ms(300, 0, 0);
    float worst = 0.0f, quiet = 1e9f;
    const float lv[] = { 0.03f, 0.15f, 0.5f };
    for (int k = 0; k < 3; ++k) {
        sig_hz = 196.0f; sig_amp = lv[k];
        float pk; run_ms(1500, &pk, 0);
        if (pk > worst) worst = pk;
        if (pk < quiet) quiet = pk;
    }
    sig_amp = 0.0f; run_ms(3000, 0, 0);
    int nan = 0; for (uint32_t i = 0; i < 128; ++i) if (outbuf[i] != outbuf[i]) nan = 1;
    CHECK(!nan, "no NaN with everything on");
    CHECK(quiet > 0.005f && worst <= 1.0f, "it sounds, and stays under full scale (%.3f .. %.3f)", quiet, worst);
    printf("acoustic chain: quietest %.3f, loudest %.3f\n", quiet, worst);
    teardown();
}

int main(void)
{
    walk_never_meets_fuzz();
    names_and_preamp();
    everything_on();
    if (fail) { printf("%d FAILURE(S)\n", fail); return 1; }
    printf("ACOUSTIC ALL OK\n");
    return 0;
}

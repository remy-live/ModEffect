/* Native bench for MFX: simulated HMI screen, gestures, DSP sanity, random session. */
#define MFX_DEBUG_STAGES
#include "../src/mfx.c"
#include <math.h>
#include <string.h>
#include <assert.h>

/* ----------------------------------------------------------- fake HMI */

typedef struct {
    int port; int is_encoder;
    char label[32], value[32], unit[32];
    float indicator; int led; int brightness; int blinking; int blink_on, blink_off;
    long msgs, text_msgs;
} FakeSurface;
static long total_text_msgs = 0;
static struct { int count; char title[32], body[32]; void *addr; } popup;

static FakeSurface surf[N_DISP];
static long total_msgs = 0;
static int caps_declared = 0;   /* 0 = his machine (caps == 0, flags == 0); 1 = declared caps */
static int fail = 0;

#define CHECK(c, ...) do { if (!(c)) { fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void check_text(FakeSurface *s, const char *what, const char *t)
{
    size_t max = (s->is_encoder && strcmp(what, "unit")) ? 8 : 7;
    /* a single space is how an emptied zone is cleared: the firmware keeps
       the old text if nothing is sent */
    CHECK(!*t || t[strlen(t) - 1] != ' ' || !strcmp(t, " "),
          "%s on port %d ends with a space: '%s'", what, s->port, t);
    CHECK(strlen(t) <= max, "%s on port %d too long: '%s'", what, s->port, t);
    for (const char *p = t; *p; ++p)
        CHECK((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == ' ' || *p == '.' || *p == '_' || *p == '^' || *p == '<' || *p == '>' || *p == '-' || *p == '/'
              || *p == '|' || *p == '[' || *p == ']' || *p == '+' || *p == '=',   /* needle and hold track */
              "%s on port %d has a forbidden char %d in '%s'", what, s->port, *p, t);
}

static void fk_led_blink(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int on, int off)
{ FakeSurface *s = a; s->led = c; s->blinking = (on != 0); s->blink_on = on; s->blink_off = off; s->msgs++; total_msgs++; }
static void fk_led_bright(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int b)
{ FakeSurface *s = a; s->led = c; s->brightness = b; s->blinking = 0; s->msgs++; total_msgs++; }
static void fk_label(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char *t)
{ FakeSurface *s = a; check_text(s, "label", t); snprintf(s->label, 32, "%s", t); s->msgs++; s->text_msgs++; total_msgs++; total_text_msgs++; }
static void fk_value(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char *t)
{ FakeSurface *s = a; check_text(s, "value", t); snprintf(s->value, 32, "%s", t); s->msgs++; s->text_msgs++; total_msgs++; total_text_msgs++; }
static void fk_unit(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char *t)
{ FakeSurface *s = a; check_text(s, "unit", t); snprintf(s->unit, 32, "%s", t); s->msgs++; s->text_msgs++; total_msgs++; total_text_msgs++; }
static void fk_ind(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, float p)
{ FakeSurface *s = a; CHECK(p >= 0.0f && p <= 1.0f, "indicator out of range %f", p); s->indicator = p; s->msgs++; s->text_msgs++; total_msgs++; total_text_msgs++; }
static void fk_popup(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_Popup_Style st, const char *t, const char *m)
{ FakeSurface *s = a; s->msgs++; total_msgs++; popup.count++; popup.addr = a; snprintf(popup.title, 32, "%s", t); snprintf(popup.body, 32, "%s", m);
  CHECK(strlen(m) <= 11, "popup body too long (would scroll): '%s'", m); CHECK(!strchr(m, '\n'), "newline in popup"); }

static LV2_HMI_WidgetControl fake_wc = {
    NULL, sizeof(LV2_HMI_WidgetControl),
    fk_led_blink, fk_led_bright, fk_label, fk_value, fk_unit, fk_ind, fk_popup
};
static LV2_Feature hmi_feat = { LV2_HMI__WidgetControl, &fake_wc };

/* mock of the kx change-request feature: a host that agrees (unless told
   not to) and lands the value on the port a little later, like mod-host */
static float ctl[N_PORTS];
static struct { int used; uint32_t index; float value; double land_ms; } inflight[64];
static double mock_ms = 0, land_delay_ms = 60;
static int host_declines = 0, req_count = 0;
static LV2_ControlInputPort_Change_Status mock_request(LV2_ControlInputPort_Change_Request_Handle h, uint32_t index, float value)
{
    (void)h; req_count++;
    if (host_declines) return LV2_CONTROL_INPUT_PORT_CHANGE_ERR_UNKNOWN;
    for (int i = 0; i < 64; ++i) if (!inflight[i].used) {
        inflight[i].used = 1; inflight[i].index = index; inflight[i].value = value; inflight[i].land_ms = mock_ms + land_delay_ms;
        return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS;
    }
    return LV2_CONTROL_INPUT_PORT_CHANGE_ERR_UNKNOWN;
}
static void mock_land(void)
{
    for (int i = 0; i < 64; ++i) if (inflight[i].used && mock_ms >= inflight[i].land_ms) { ctl[inflight[i].index] = inflight[i].value; inflight[i].used = 0; }
}
static LV2_ControlInputPort_Change_Request mock_req = { NULL, mock_request };
static LV2_Feature req_feat = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &mock_req };
/* a real host always hands urid:map; state:interface needs it */
static const char *urid_tab[64]; static int urid_n = 0;
static LV2_URID bench_map(LV2_URID_Map_Handle h, const char *uri)
{
    (void)h;
    for (int i = 0; i < urid_n; ++i) if (!strcmp(urid_tab[i], uri)) return (LV2_URID)(i + 1);
    urid_tab[urid_n] = uri; return (LV2_URID)(++urid_n);
}
static LV2_URID_Map bench_map_s = { NULL, bench_map };
static const LV2_Feature map_feat = { LV2_URID__map, &bench_map_s };
static const LV2_Feature *feats[] = { &hmi_feat, &req_feat, &map_feat, NULL };

/* ---------------------------------------------------------- harness */

#define MAXBLK 1024
static float inbuf[MAXBLK], outbuf[MAXBLK];
static Mfx *plug;
static double fs;
static const LV2_HMI_PluginNotification *notif;

static int silent = 0;
static void run_ms(double ms, float *peak, float *maxdelta);

static void assign_all(int select_on_encoder)
{
    for (int i = 0; i < N_DISP; ++i) {
        surf[i].port = DISP_PORT[i];
        surf[i].is_encoder = (i == D_SELECT) ? select_on_encoder : (i >= D_ENC1 ? 1 : 0);
        LV2_HMI_AddressingInfo info;
        memset(&info, 0, sizeof info);
        if (caps_declared) {
            if (surf[i].is_encoder)
                info.caps = LV2_HMI_AddressingCapability_Label | LV2_HMI_AddressingCapability_Value |
                            LV2_HMI_AddressingCapability_Unit | LV2_HMI_AddressingCapability_Indicator;
            else
                info.caps = LV2_HMI_AddressingCapability_LED | LV2_HMI_AddressingCapability_Label |
                            LV2_HMI_AddressingCapability_Value;
        }
        long before = total_msgs;
        notif->addressed(plug, DISP_PORT[i], &surf[i], &info);
        CHECK(total_msgs == before, "nothing may be sent from inside addressed() (port %u)", DISP_PORT[i]);
    }
    silent = 1; run_ms(2500, 0, 0); silent = 0;   /* let the first full paint go out (12 faces) */
}

static void setup(double rate)
{
    fs = rate;
    memset(surf, 0, sizeof surf);
    total_msgs = 0;
    plug = (Mfx *)instantiate(&descriptor, rate, "", feats);
    plug->hello_done = true;   /* the build popup is for the machine; tests start after it */
    assert(plug);
    notif = (const LV2_HMI_PluginNotification *)extension_data(LV2_HMI__PluginNotification);
    assert(notif);
    /* defaults from the TTL */
    memset(ctl, 0, sizeof ctl);
    ctl[P_LOOP_CUT] = 1; for (int k_ = 0; k_ <= N_FX + 1; ++k_) ctl[P_FOLLOW0 + k_] = (k_ == SLOT_AMP) ? 0.0f : 1.0f;
    ctl[P_SELECT] = 1; ctl[P_XFADE] = 500; ctl[P_HOLD] = 2000;
    ctl[P_DRIVE] = 0.5f; ctl[P_DRIVE_TONE] = 5000; ctl[P_DRIVE_LEVEL] = 0; ctl[P_DRIVE_TYPE] = 0;
    ctl[P_FUZZ] = 0.6f; ctl[P_FUZZ_TONE] = 4500; ctl[P_FUZZ_LEVEL] = 0;
    ctl[P_CH_RATE] = 0.4f; ctl[P_CH_DEPTH] = 0.5f; ctl[P_CH_MIX] = 0.5f;
    ctl[P_DL_TIME] = 400; ctl[P_DL_FB] = 0.4f; ctl[P_DL_MIX] = 0.4f; ctl[P_DL_TAIL] = 0; ctl[P_GATE] = -90;
    ctl[P_SOLO_BODY] = 5; ctl[P_SOLO_SUSTAIN] = 0.5f; ctl[P_SOLO_LEVEL] = 4;
    ctl[P_TREM_DEPTH] = 0.6f; ctl[P_TREM_SHAPE] = 0.3f; ctl[P_TREM_DIV] = 2;
    ctl[P_DL_DIV] = 0; ctl[P_DL_TONE] = 3500; ctl[P_DL_WOW] = 0.15f; ctl[P_TUNER_REF] = 440;
    ctl[P_AMP_GAIN] = 0.35f; ctl[P_AMP_MID] = 0.5f; ctl[P_AMP_LEVEL] = 0; ctl[P_AMP_MASTER] = 0.75f; ctl[P_AMP_BRIGHT] = 0.55f; ctl[P_AMP_GATE_DB] = -80.0f;
    ctl[P_RV_DECAY] = 0.5f; ctl[P_RV_DAMPING] = 0.4f; ctl[P_RV_MIX] = 0.3f;
    ctl[P_RV_RATIO] = 2.0f; ctl[P_RV_TONE] = 0.6f; ctl[P_RV_SHIMMER] = 0.0f; ctl[P_RV_MENU] = 0; ctl[P_RV_LEVEL] = 0;
    for (int k = P_CH_DRIVE; k <= P_CH_REV; ++k) ctl[k] = 0;
    for (int k = P_CHON_DRIVE; k <= P_CHON_REV; ++k) ctl[k] = 0;   /* push buttons at rest */
    ctl[P_DRIVE_GATE_DB] = ctl[P_FUZZ_GATE_DB] = ctl[P_AMP_GATE_DB] = -80.0f;   /* gates OFF */
    ctl[P_ENC4] = ctl[P_ENC5] = ctl[P_ENC6] = 0.5f;
    ctl[P_AMP_BASS] = 0.5f; ctl[P_AMP_TREBLE] = 0.5f; ctl[P_AMP_PRESENCE] = 0.4f;
    ctl[P_OCT_MIX] = 0.5f; ctl[P_OCT_TONE] = 1200; ctl[P_OCT_SPLIT] = 500;
    ctl[P_ENC1] = ctl[P_ENC2] = ctl[P_ENC3] = 0.5f;
    memset(&popup, 0, sizeof popup);
    memset(inflight, 0, sizeof inflight); host_declines = 0; req_count = 0;
    connect_port(plug, P_IN, inbuf);
    connect_port(plug, P_OUT, outbuf);
    for (int i = 2; i < N_PORTS; ++i) connect_port(plug, i, &ctl[i]);
    activate(plug);
    silent = 1; run_ms(50, 0, 0); silent = 0;   /* the host runs at rest before anyone presses */
}

static void teardown(void) { cleanup(plug); plug = NULL; }

static double phase = 0;
static float sig_amp = 0.1f, sig_hz = 220.0f;

/* run n samples of a test tone, return peak |out| and max |delta| */
static void run_ms(double ms, float *peak, float *maxdelta)
{
    long n = (long)(ms * 0.001 * fs);
    float pk = 0, md = 0, prev = 0;
    while (n > 0) {
        uint32_t blk = n > 128 ? 128 : (uint32_t)n;
        for (uint32_t i = 0; i < blk; ++i) {
            inbuf[i] = silent ? 0.0f : sig_amp * (float)sin(phase);
            phase += 2 * M_PI * sig_hz / fs;
        }
        run(plug, blk);
        mock_ms += blk * 1000.0 / fs; mock_land();
        for (uint32_t i = 0; i < blk; ++i) {
            float o = outbuf[i];
            CHECK(isfinite(o), "non-finite output");
            float a = fabsf(o); if (a > pk) pk = a;
            float d = fabsf(o - prev); if (d > md) md = d; prev = o;
        }
        n -= blk;
    }
    if (peak) *peak = pk;
    if (maxdelta) *maxdelta = md;
}

static void press(int port) { ctl[port] = 1; }
static void release(int port) { ctl[port] = 0; }
static void tap(int port, double ms) { press(port); run_ms(ms, 0, 0); release(port); run_ms(1, 0, 0); }

/* ------------------------------------------------------------ tests */

static void test_passthrough(void)
{
    setup(48000); assign_all(1);
    float pk; run_ms(500, &pk, 0);
    CHECK(fabsf(pk - sig_amp) < 0.02f, "passthrough peak %f expected %f", pk, sig_amp);
    CHECK(!strcmp(surf[D_NAV].label, "DRIVE"), "nav label '%s'", surf[D_NAV].label);
    CHECK(!strcmp(surf[D_NAV].value, "......."), "nav marks '%s'", surf[D_NAV].value);
    CHECK(!strcmp(surf[D_SELECT].value, "......."), "select marks '%s'", surf[D_SELECT].value);
    CHECK(!strcmp(surf[D_SELECT].unit, "^"), "select caret '%s'", surf[D_SELECT].unit);
    CHECK(fabsf(surf[D_SELECT].indicator - 1.0f / 10.0f) < 1e-4, "indicator %f", surf[D_SELECT].indicator);
    for (int i = 0; i < N_FX; ++i) CHECK(!strcmp(surf[D_DRIVE + i].value, "OFF"), "fx %d value '%s'", i, surf[D_DRIVE + i].value);
    CHECK(surf[D_NAV].led == LV2_HMI_LED_Colour_Off, "nav led should be off");
    CHECK(!strcmp(surf[D_VALIDATE].label, "DRIVE") && !strcmp(surf[D_VALIDATE].value, "OFF"),
          "validate initial display '%s'/'%s'", surf[D_VALIDATE].label, surf[D_VALIDATE].value);
    printf("passthrough ok (peak %.3f)\n", pk);
    teardown();
}

static void test_nav_gestures(void)
{
    setup(48000); assign_all(1);
    /* BUILD11: everything is decided at the RELEASE — short = next, held
       past half a second = previous */
    press(P_NAV); run_ms(100, 0, 0);
    CHECK(plug->sel == FX_DRIVE, "nothing moves while the foot is down, sel=%d", plug->sel);
    release(P_NAV); run_ms(300, 0, 0);
    CHECK(plug->sel == FX_FUZZ, "short press = next, sel=%d", plug->sel);
    CHECK(!strcmp(surf[D_NAV].label, "FUZZ"), "nav label '%s'", surf[D_NAV].label);
    press(P_NAV); run_ms(700, 0, 0);
    CHECK(plug->sel == FX_DRIVE, "previous fires WHILE HELD, sel=%d", plug->sel);
    release(P_NAV); run_ms(300, 0, 0);
    CHECK(plug->sel == FX_DRIVE, "and the release adds nothing, sel=%d", plug->sel);
    press(P_NAV); run_ms(700, 0, 0); release(P_NAV); run_ms(300, 0, 0);
    CHECK(plug->sel == SLOT_TUNER, "previous from DRIVE wraps onto TUNER, sel=%d", plug->sel);
    press(P_NAV); run_ms(100, 0, 0); release(P_NAV); run_ms(300, 0, 0);
    CHECK(plug->sel == FX_DRIVE, "next from TUNER wraps to DRIVE, sel=%d", plug->sel);
    /* encoder select: absolute, reacts to change */
    ctl[P_SELECT] = 4; run_ms(50, 0, 0);
    CHECK(plug->sel == FX_DELAY && !strcmp(surf[D_NAV].label, "DELAY"), "encoder select to DELAY");
    press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(200, 0, 0);
    CHECK(plug->sel == FX_SOLO && !plug->tap_mode, "short press on DELAY steps to SOLO without arming, sel=%d", plug->sel);
    CHECK(!plug->tap_mode, "a short press must not arm tap mode");
    printf("nav gestures ok\n");
    teardown();
}

static void test_validate(void)
{
    setup(48000); assign_all(1);
    /* VALIDATE toggles whatever NAV points at; NAV itself never toggles */
    tap(P_VALIDATE, 50); run_ms(200, 0, 0);
    CHECK(plug->fx_on[FX_DRIVE], "validate should turn DRIVE on");
    CHECK(!strcmp(surf[D_VALIDATE].label, "DRIVE") && !strcmp(surf[D_VALIDATE].value, "ON"),
          "validate display '%s'/'%s'", surf[D_VALIDATE].label, surf[D_VALIDATE].value);
    CHECK(surf[D_VALIDATE].led == LV2_HMI_LED_Colour_Red, "validate led red expected");
    CHECK(!strcmp(surf[D_NAV].value, "0......"), "nav marks after validate: '%s'", surf[D_NAV].value);
    press(P_NAV); run_ms(10, 0, 0); release(P_NAV); run_ms(50, 0, 0);   /* -> FUZZ, must not touch DRIVE */
    CHECK(plug->sel == FX_FUZZ && plug->fx_on[FX_DRIVE] && !plug->fx_on[FX_FUZZ],
          "nav must not toggle: sel=%d drive=%d fuzz=%d", plug->sel, plug->fx_on[FX_DRIVE], plug->fx_on[FX_FUZZ]);
    tap(P_VALIDATE, 50); run_ms(50, 0, 0);
    CHECK(plug->fx_on[FX_FUZZ], "validate should turn FUZZ on while pointed");
    tap(P_VALIDATE, 50); run_ms(50, 0, 0);
    CHECK(!plug->fx_on[FX_FUZZ] && plug->fx_on[FX_DRIVE], "second validate turns FUZZ back off, DRIVE untouched");
    printf("validate ok\n");
    teardown();
}

static void test_tap_delay(void)
{
    setup(48000); assign_all(1);
    ctl[P_SELECT] = 4; run_ms(50, 0, 0);
    CHECK(plug->sel == FX_DELAY, "setup: pointing DELAY");
    long popups0 = popup.count;

    /* hold NAV on DELAY arms: popup with the current tempo on NAV's own
       addressing, VALIDATE blinks AT the tempo (400 ms -> 200/200) */
    press(P_VALIDATE); run_ms(2200, 0, 0);
    CHECK(plug->tap_mode, "armed while still held (VALIDATE now carries the door)");
    run_ms(500, 0, 0);                       /* the popup goes out after the faces */
    CHECK(popup.count >= popups0 + 1 && !strcmp(popup.title, "TEMPO") && !strcmp(popup.body, "400 MS"),
          "arming popup: count %ld title '%s' body '%s'", popup.count - popups0, popup.title, popup.body);
    CHECK(surf[D_VALIDATE].blinking && surf[D_VALIDATE].blink_on == 200 && surf[D_VALIDATE].blink_off == 200 &&
          surf[D_VALIDATE].led == LV2_HMI_LED_Colour_Green,
          "validate should blink green at the tempo (on %d off %d led %d)", surf[D_VALIDATE].blink_on, surf[D_VALIDATE].blink_off, surf[D_VALIDATE].led);
    CHECK(!strcmp(surf[D_VALIDATE].label, "TEMPO") && !strcmp(surf[D_VALIDATE].value, "400 MS"),
          "validate face while armed '%s'/'%s'", surf[D_VALIDATE].label, surf[D_VALIDATE].value);
    release(P_VALIDATE); run_ms(50, 0, 0);
    CHECK(plug->tap_mode && plug->sel == FX_DELAY, "release after arming must not disarm or advance");

    /* screen freeze: right after the popup, no text/bar for ~2 s (LEDs allowed).
       The 500 ms wait above already spent part of it, so measure what is left. */
    long t0 = total_text_msgs;
    run_ms(1000, 0, 0);
    CHECK(total_text_msgs == t0, "screen must stay frozen while the popup shows (%ld text msgs)", total_text_msgs - t0);
    run_ms(1200, 0, 0);
    CHECK(total_text_msgs > t0, "screen must be rebuilt once the popup is gone");

    /* first click: LED dark, waiting */
    press(P_VALIDATE); run_ms(60, 0, 0); release(P_VALIDATE); run_ms(200, 0, 0);
    CHECK(plug->tap_count == 1, "first click recorded");
    CHECK(!surf[D_VALIDATE].blinking && surf[D_VALIDATE].led == LV2_HMI_LED_Colour_Off, "led dark between the two clicks (blink=%d led=%d)", surf[D_VALIDATE].blinking, surf[D_VALIDATE].led);
    CHECK(!strcmp(surf[D_VALIDATE].value, "TAP 2"), "waiting the second click: '%s'", surf[D_VALIDATE].value);
    /* second click, 620 ms after the first: tempo, popup on VALIDATE, blink at 310/310 */
    run_ms(360, 0, 0);
    popups0 = popup.count;
    press(P_VALIDATE); run_ms(60, 0, 0); release(P_VALIDATE); run_ms(600, 0, 0);
    CHECK(fabsf(plug->dl_time_target_ms - 620.0f) < 25.0f, "tapped %.1f ms, expected ~620", plug->dl_time_target_ms);
    CHECK(popup.count >= popups0 + 1 && !strcmp(popup.body, "620 MS"),
          "tempo popup after the second click: '%s'", popup.body);
    CHECK(surf[D_VALIDATE].blinking && surf[D_VALIDATE].blink_on == 310, "blink at the new tempo (on %d)", surf[D_VALIDATE].blink_on);
    CHECK(!plug->fx_on[FX_DELAY], "taps must not toggle the effect");
    CHECK(fabsf(ctl[P_DL_TIME_OUT] - plug->dl_time_target_ms) < 1.0f, "delay_time_out mirrors the tempo");
    run_ms(2500, 0, 0);   /* let the popup expire */

    /* not happy: do it over — two more clicks 300 ms apart */
    press(P_VALIDATE); run_ms(60, 0, 0); release(P_VALIDATE); run_ms(240, 0, 0);
    press(P_VALIDATE); run_ms(60, 0, 0); release(P_VALIDATE); run_ms(100, 0, 0);
    CHECK(fabsf(plug->dl_time_target_ms - 300.0f) < 25.0f, "second pair tapped %.1f ms, expected ~300", plug->dl_time_target_ms);
    run_ms(2500, 0, 0);

    /* write-back: the delay_time port now carries the tap; moving it on the
       web afterwards is a real change and is adopted */
    CHECK(fabsf(ctl[P_DL_TIME] - plug->dl_time_target_ms) < 1.0f, "delay_time port carries the tap: %.0f", ctl[P_DL_TIME]);
    ctl[P_DL_TIME] = 400; run_ms(50, 0, 0);
    CHECK(fabsf(plug->dl_time_target_ms - 400.0f) < 1.0f, "a web move of delay_time is adopted: %.0f", plug->dl_time_target_ms);

    /* NAV validates and leaves the mode — and stays on DELAY */
    press(P_NAV); run_ms(100, 0, 0);
    CHECK(!plug->tap_mode && plug->sel == FX_DELAY, "nav exits the mode without moving (armed=%d sel=%d)", plug->tap_mode, plug->sel);
    release(P_NAV); run_ms(300, 0, 0);
    CHECK(plug->sel == FX_DELAY && !plug->tap_mode, "release of that press does nothing either");
    CHECK(!surf[D_VALIDATE].blinking && !strcmp(surf[D_VALIDATE].label, "DELAY"), "validate back to its normal face '%s' blink=%d", surf[D_VALIDATE].label, surf[D_VALIDATE].blinking);
    tap(P_VALIDATE, 50); run_ms(50, 0, 0);
    CHECK(plug->fx_on[FX_DELAY], "validate toggles again once out of the mode");
    /* and NAV navigates again */
    press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(50, 0, 0);
    CHECK(plug->sel == FX_SOLO, "next nav press steps on, sel=%d", plug->sel);

    /* arming also works on TREM (same tempo) */
    ctl[P_SELECT] = 6; run_ms(300, 0, 0);
    press(P_VALIDATE); run_ms(2200, 0, 0);
    CHECK(plug->tap_mode, "arming works on TREM too");
    release(P_VALIDATE); run_ms(300, 0, 0);
    CHECK(surf[D_VALIDATE].led == LV2_HMI_LED_Colour_White, "and blinks white there (led %d)", surf[D_VALIDATE].led);
    press(P_NAV); run_ms(50, 0, 0); release(P_NAV); run_ms(200, 0, 0);
    CHECK(!plug->tap_mode && plug->sel == FX_TREM, "nav closes it, still on TREM");

    /* NAV can no longer arm anything: the tempo door moved to VALIDATE, so a
       hold on NAV is always and only "previous", fired while held */
    ctl[P_SELECT] = 3; run_ms(300, 0, 0);          /* CHORUS */
    press(P_NAV); run_ms(700, 0, 0);
    CHECK(plug->sel == FX_FUZZ && !plug->tap_mode, "a hold on NAV goes back one and arms nothing (sel=%d)", plug->sel);
    run_ms(1600, 0, 0);
    CHECK(plug->sel == FX_FUZZ, "keeping it down adds nothing (sel=%d)", plug->sel);
    release(P_NAV); run_ms(300, 0, 0);
    CHECK(plug->sel == FX_FUZZ && !plug->tap_mode, "and neither does the release, sel=%d", plug->sel);
    printf("tap tempo ok (tapped %.1f ms, %d popups)\n", plug->dl_time_target_ms, popup.count);
    teardown();
}

/* EQ10-style helpers: one detent = 0.01 on the port, one per block */
static void turn(int port, int n, double gap_ms)
{
    int dir = n < 0 ? -1 : 1;
    for (int i = 0; i < (n < 0 ? -n : n); ++i) {
        ctl[port] += 0.01f * dir;
        if (ctl[port] < 0) ctl[port] = 0;
        if (ctl[port] > 1) ctl[port] = 1;
        run_ms(gap_ms, 0, 0);
    }
}

static void test_encoders(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    /* faces: name / value / unit / bar of the pointed effect */
    CHECK(!strcmp(surf[D_ENC1].label, "DRIVE") && !strcmp(surf[D_ENC1].value, "0.50"), "enc1 face '%s'/'%s'", surf[D_ENC1].label, surf[D_ENC1].value);
    CHECK(!strcmp(surf[D_ENC2].label, "TONE") && !strcmp(surf[D_ENC2].value, "5000") && !strcmp(surf[D_ENC2].unit, "HZ"), "enc2 face '%s'/'%s'/'%s'", surf[D_ENC2].label, surf[D_ENC2].value, surf[D_ENC2].unit);
    CHECK(fabsf(surf[D_ENC1].indicator - 0.5f) < 1e-3f, "enc1 bar %.2f", surf[D_ENC1].indicator);
    /* a detent is a detent: ten slow clicks = +0.10, immediately, wherever the knob sits */
    turn(P_ENC1, 10, 120); run_ms(300, 0, 0);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.6f) < 1e-3f, "ten slow detents = +0.10: %.2f", plug->pval[P_DRIVE]);
    CHECK(!strcmp(surf[D_ENC1].value, "0.60") && fabsf(surf[D_ENC1].indicator - 0.6f) < 1e-3f, "enc1 shows 0.60 and the bar follows ('%s' %.2f)", surf[D_ENC1].value, surf[D_ENC1].indicator);
    turn(P_ENC1, -3, 120);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.57f) < 1e-3f, "three back = 0.57: %.2f", plug->pval[P_DRIVE]);
    /* a flick: fast detents count five each, and the first of the flick is slow */
    turn(P_ENC3, 4, 20); run_ms(300, 0, 0);
    CHECK(fabsf(plug->pval[P_DRIVE_LEVEL] - (0.5f + 3 * 2.5f)) < 0.01f, "flick: 1 slow + 3 fast detents of 0.5 dB = %.1f dB (expected 8.0)", plug->pval[P_DRIVE_LEVEL]);
    CHECK(!strcmp(surf[D_ENC3].value, "8.0"), "level shown '%s'", surf[D_ENC3].value);
    turn(P_ENC3, 10, 20); run_ms(300, 0, 0);
    CHECK(fabsf(plug->pval[P_DRIVE_LEVEL] - 12.0f) < 0.01f && !strcmp(surf[D_ENC3].value, "12.0"), "clamped at the top: %.1f '%s'", plug->pval[P_DRIVE_LEVEL], surf[D_ENC3].value);
    /* change effect: same knob, no jump, the fuzz keeps its value and moves from there */
    ctl[P_SELECT] = 2; run_ms(600, 0, 0);
    CHECK(!strcmp(surf[D_ENC1].label, "FUZZ") && !strcmp(surf[D_ENC1].value, "0.60"), "remapped to FUZZ: '%s'/'%s'", surf[D_ENC1].label, surf[D_ENC1].value);
    turn(P_ENC1, -5, 120);
    CHECK(fabsf(plug->pval[P_FUZZ] - 0.55f) < 1e-3f, "fuzz moves from its own value: %.2f", plug->pval[P_FUZZ]);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.57f) < 1e-3f, "drive untouched by the fuzz knob: %.2f", plug->pval[P_DRIVE]);
    /* the web slider moving is adopted, then the knob keeps counting from there */
    ctl[P_FUZZ] = 0.3f; run_ms(100, 0, 0);
    turn(P_ENC1, 2, 120);
    CHECK(fabsf(plug->pval[P_FUZZ] - 0.32f) < 1e-3f, "web change adopted then +2 detents: %.2f", plug->pval[P_FUZZ]);
    /* a snapshot recall (big jump on the port) is not a hand: no step */
    ctl[P_ENC1] = ctl[P_ENC1] > 0.5f ? 0.1f : 0.9f; run_ms(100, 0, 0);
    CHECK(fabsf(plug->pval[P_FUZZ] - 0.32f) < 1e-3f, "a big jump moves nothing: %.2f", plug->pval[P_FUZZ]);
    /* the stops: stuck clockwise at 1.0, one detent back answers at once */
    ctl[P_ENC1] = 0.99f; run_ms(100, 0, 0); ctl[P_ENC1] = 1.0f; run_ms(120, 0, 0);
    float at_stop = plug->pval[P_FUZZ];
    turn(P_ENC1, 5, 120);                         /* clamped at 1.0: no change arrives */
    CHECK(fabsf(plug->pval[P_FUZZ] - at_stop) < 1e-3f, "at the stop nothing moves (%.2f)", plug->pval[P_FUZZ]);
    turn(P_ENC1, -1, 120);
    CHECK(fabsf(plug->pval[P_FUZZ] - (at_stop - 0.01f)) < 1e-3f, "one detent back answers immediately: %.2f", plug->pval[P_FUZZ]);
    /* log parameter: TONE by ratio */
    ctl[P_SELECT] = 1; run_ms(600, 0, 0);
    float t0 = plug->pval[P_DRIVE_TONE];
    turn(P_ENC2, 10, 120);
    CHECK(plug->pval[P_DRIVE_TONE] > t0 * 1.20f && plug->pval[P_DRIVE_TONE] < t0 * 1.24f, "ten detents on TONE = x1.22: %.0f -> %.0f", t0, plug->pval[P_DRIVE_TONE]);
    /* the value really reaches the DSP: LEVEL lifts the fuzz output */
    ctl[P_SELECT] = 2; run_ms(600, 0, 0);
    tap(P_FUZZ_ON, 50); run_ms(600, 0, 0);
    float pk0; run_ms(300, &pk0, 0);
    ctl[P_ENC3] = 0.5f; run_ms(100, 0, 0);       /* park the knob mid-course (jump, no step) */
    turn(P_ENC3, 30, 20); run_ms(600, 0, 0);     /* a flick to +12 dB */
    float pk1; run_ms(300, &pk1, 0);
    CHECK(fabsf(plug->pval[P_FUZZ_LEVEL] - 12.0f) < 0.01f, "enc3 -> level %.1f dB", plug->pval[P_FUZZ_LEVEL]);
    CHECK(pk1 > pk0 * 2.5f, "level from the knob reaches the sound: %.3f -> %.3f", pk0, pk1);
    /* DELAY's third knob is the subdivision, shown as a note value */
    ctl[P_SELECT] = 4; run_ms(600, 0, 0);
    CHECK(!strcmp(surf[D_ENC3].label, "DIV") && !strcmp(surf[D_ENC3].value, "1/4"), "delay div face '%s'/'%s'", surf[D_ENC3].label, surf[D_ENC3].value);
    ctl[P_ENC3] = 0.5f; run_ms(100, 0, 0);
    turn(P_ENC3, 2, 120); run_ms(200, 0, 0);
    CHECK(fabsf(plug->pval[P_DL_DIV] - 2.0f) < 0.01f && !strcmp(surf[D_ENC3].value, "1/8"), "two detents -> eighth: %.0f '%s'", plug->pval[P_DL_DIV], surf[D_ENC3].value);

    /* TREM's DIV: one position per detent, never accelerated */
    ctl[P_SELECT] = 6; run_ms(600, 0, 0);
    CHECK(!strcmp(surf[D_ENC3].label, "DIV") && !strcmp(surf[D_ENC3].value, "2"), "div face '%s'/'%s'", surf[D_ENC3].label, surf[D_ENC3].value);
    ctl[P_ENC3] = 0.5f; run_ms(100, 0, 0);
    turn(P_ENC3, 3, 20);
    CHECK(fabsf(plug->pval[P_TREM_DIV] - 4.0f) < 0.01f, "div: three fast detents = two positions, clamped at 4: %.0f", plug->pval[P_TREM_DIV]);
    turn(P_ENC3, -2, 120);
    CHECK(fabsf(plug->pval[P_TREM_DIV] - 1.0f) < 0.01f, "div back to 1: %.0f", plug->pval[P_TREM_DIV]);
    printf("encoders ok (tone %.0f, level lift x%.1f)\n", plug->pval[P_DRIVE_TONE], pk1 / pk0);
    teardown();
}

static void test_tremolo(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    ctl[P_TREM_DEPTH] = 1.0f; ctl[P_TREM_SHAPE] = 0.0f; ctl[P_DL_TIME] = 400; ctl[P_TREM_DIV] = 2;   /* 200 ms period */
    run_ms(100, 0, 0);
    tap(P_TREM_ON, 50); run_ms(500, 0, 0);
    CHECK(plug->fx_on[FX_TREM], "trem on");
    /* 10 ms windows over 800 ms: count the dips -> 4 periods */
    int low = 1, dips = 0; float pks[80];
    for (int w = 0; w < 80; ++w) { float pk; run_ms(10, &pk, 0); pks[w] = pk; }
    float mx = 0; for (int w = 0; w < 80; ++w) if (pks[w] > mx) mx = pks[w];
    for (int w = 0; w < 80; ++w) { int l = pks[w] < 0.3f * mx; if (l && !low) dips++; low = l; }
    CHECK(dips == 4, "expected 4 dips in 800 ms at 5 Hz, got %d", dips);
    CHECK(mx > sig_amp * 1.3f, "level compensation: peaks %.3f should exceed the input %.3f", mx, sig_amp);
    /* square shape: dips get sharper (more windows near the floor) */
    ctl[P_TREM_SHAPE] = 1.0f; run_ms(300, 0, 0);
    int floor_sine = 0, floor_sq = 0;
    for (int w = 0; w < 80; ++w) if (pks[w] < 0.15f * mx) floor_sine++;
    for (int w = 0; w < 80; ++w) { float pk; run_ms(10, &pk, 0); if (pk < 0.15f * mx) floor_sq++; }
    CHECK(floor_sq > floor_sine, "square should sit at the floor longer (%d vs %d windows)", floor_sq, floor_sine);
    printf("tremolo ok (%d dips, floor sine %d / square %d)\n", dips, floor_sine, floor_sq);
    teardown();
}

/* BUILD56: a level per effect for chorus, delay, tremolo — and the delay
   goes back to 0 dB when it is switched off */
static void test_levels(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    ctl[P_DL_MIX] = 0.0f; run_ms(200, 0, 0);
    tap(P_DELAY_ON, 50); run_ms(400, 0, 0);
    CHECK(plug->fx_on[FX_DELAY], "levels: delay on");
    float p0 = 0, p1 = 0, p2 = 0;
    run_ms(200, &p0, 0);
    ctl[P_DL_LEVEL] = -12.0f; run_ms(300, 0, 0); run_ms(200, &p1, 0);
    CHECK(p1 < p0 * 0.35f && p1 > p0 * 0.15f, "levels: delay -12 dB while on (%.3f -> %.3f)", p0, p1);
    tap(P_DELAY_ON, 50); run_ms(400, 0, 0); run_ms(200, &p2, 0);
    CHECK(p2 > p0 * 0.9f, "levels: delay off, back to 0 dB (%.3f)", p2);
    ctl[P_DL_LEVEL] = 0.0f;
    { float c0 = 0;
      tap(P_CHORUS_ON, 50); run_ms(400, 0, 0); run_ms(300, &c0, 0);
      ctl[P_CH_LEVEL] = 6.0f; run_ms(300, 0, 0); run_ms(300, &p1, 0);
      CHECK(p1 > c0 * 1.6f && p1 < c0 * 2.4f, "levels: chorus +6 dB (%.3f -> %.3f)", c0, p1); }
    printf("levels ok (%.3f / %.3f / %.3f)\n", p0, p1, p2);
    teardown();
}

/* the host tells us nothing about the source: the foot is recognised by
   the DURATION of the high state */
static void test_sources(void)
{
    setup(48000); assign_all(1);
    /* foot: 1 then 0 within 50 ms -> ONE toggle */
    tap(P_FUZZ_ON, 50); run_ms(50, 0, 0);
    CHECK(plug->fx_on[FX_FUZZ], "foot tap should toggle FUZZ on");
    tap(P_FUZZ_ON, 50); run_ms(50, 0, 0);
    CHECK(!plug->fx_on[FX_FUZZ], "second foot tap toggles it off");
    /* web button (or non-momentary assignment): 1 stays -> on ; later 0 -> off */
    ctl[P_CHORUS_ON] = 1; run_ms(2000, 0, 0);
    CHECK(plug->fx_on[FX_CHORUS], "web click on -> on");
    ctl[P_CHORUS_ON] = 0; run_ms(50, 0, 0);
    CHECK(!plug->fx_on[FX_CHORUS], "web click off after a long high -> off");
    /* that long high also POINTED chorus (a hold on a dedicated switch does),
       so put the cursor back before testing VALIDATE */
    CHECK(plug->sel == FX_CHORUS, "a held dedicated switch points its effect (sel=%d)", plug->sel);
    ctl[P_SELECT] = 2; run_ms(200, 0, 0); ctl[P_SELECT] = 1; run_ms(300, 0, 0);
    /* VALIDATE acts at the release now, so a latched click cycle is ONE
       toggle. Kept under the 2 s door, which would open the pair mode. */
    ctl[P_VALIDATE] = 1; run_ms(1500, 0, 0);
    CHECK(!plug->fx_on[FX_DRIVE], "a held VALIDATE does nothing yet");
    ctl[P_VALIDATE] = 0; run_ms(200, 0, 0);
    CHECK(plug->fx_on[FX_DRIVE], "its release toggles DRIVE once");
    ctl[P_VALIDATE] = 1; run_ms(100, 0, 0); ctl[P_VALIDATE] = 0; run_ms(200, 0, 0);
    CHECK(!plug->fx_on[FX_DRIVE], "and again to turn it off");
    /* NAV from a latched source: nothing at the press, and the release of a
       very long high state means NEXT — so a full click cycle is one step
       forward, never a backward one (a latched button cannot mean "previous") */
    int before_sel = plug->sel;
    ctl[P_NAV] = 1; run_ms(3000, 0, 0);
    CHECK(plug->sel == (before_sel + N_SLOT - 1) % N_SLOT, "a latched NAV reads as one long press: previous, sel=%d", plug->sel);
    before_sel = plug->sel;
    ctl[P_NAV] = 0; run_ms(300, 0, 0);
    CHECK(plug->sel == before_sel, "and its release adds nothing, sel=%d", plug->sel);
    /* a foot hold of 1.5 s is a "previous" too, fired while held */
    before_sel = plug->sel;
    press(P_NAV); run_ms(1500, 0, 0); release(P_NAV); run_ms(300, 0, 0);
    CHECK(plug->sel == (before_sel + N_SLOT - 1) % N_SLOT, "foot hold = previous, sel=%d", plug->sel);
    teardown();
    /* saved state at load: the level of an ON port is the state */
    plug = (Mfx *)instantiate(&descriptor, 48000, "", feats);
    memset(ctl, 0, sizeof ctl);
    ctl[P_LOOP_CUT] = 1; for (int k_ = 0; k_ <= N_FX + 1; ++k_) ctl[P_FOLLOW0 + k_] = (k_ == SLOT_AMP) ? 0.0f : 1.0f; ctl[P_SELECT] = 1; ctl[P_DL_TIME] = 400;
    ctl[P_DRIVE_ON] = 1;
    connect_port(plug, P_IN, inbuf); connect_port(plug, P_OUT, outbuf);
    for (int i = 2; i < N_PORTS; ++i) connect_port(plug, i, &ctl[i]);
    activate(plug); run(plug, 256);
    CHECK(plug->fx_on[FX_DRIVE] && !plug->fx_on[FX_FUZZ], "level at load is the saved state");
    cleanup(plug); plug = NULL;
    printf("sources ok\n");
}

static void test_caps_zero(void)
{
    /* exactly what his machine sends: caps == 0, flags == 0. Everything
       must still be written, including the bar at addressing time. */
    caps_declared = 0;
    setup(48000);
    memset(surf, 0, sizeof surf);
    assign_all(1);
    CHECK(surf[D_NAV].msgs > 0, "nav surface must receive writes with caps == 0");
    CHECK(!strcmp(surf[D_NAV].label, "DRIVE"), "nav label with caps 0: '%s'", surf[D_NAV].label);
    CHECK(!strcmp(surf[D_SELECT].unit, "^"), "select unit with caps 0: '%s'", surf[D_SELECT].unit);
    CHECK(fabsf(surf[D_SELECT].indicator - 1.0f / 10.0f) < 1e-4, "bar with caps 0, sent by run(): %f", surf[D_SELECT].indicator);
    ctl[P_SELECT] = 3; run_ms(1500, 0, 0);
    CHECK(!strcmp(surf[D_SELECT].unit, "  ^"), "caret moves without trailing spaces: '%s'", surf[D_SELECT].unit);
    CHECK(surf[D_DRIVE].brightness == LV2_HMI_LED_Brightness_None || surf[D_DRIVE].msgs > 0, "led with caps 0");
    printf("caps zero ok\n");
    teardown();
}

static void test_solo(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    double in_rms = sig_amp / sqrt(2.0);
    float pk;
    run_ms(300, 0, 0);
    ctl[P_SOLO_ON] = 1; run_ms(50, 0, 0); ctl[P_SOLO_ON] = 0;   /* foot tap */
    run_ms(600, 0, 0);
    CHECK(plug->fx_on[FX_SOLO], "solo on");
    /* loud input (-23 dBFS rms): out about +level dB */
    run_ms(400, &pk, 0);
    double loud_db = 20 * log10(pk / sig_amp);
    CHECK(fabs(loud_db - 4.0) < 1.5, "solo lift on a loud note %.1f dB, expected ~+4", loud_db);
    /* quiet input: relatively louder (sustain) */
    sig_amp = 0.02f; run_ms(600, 0, 0); run_ms(400, &pk, 0);
    double quiet_db = 20 * log10(pk / sig_amp);
    sig_amp = 0.1f;
    CHECK(quiet_db - loud_db > 3.0, "sustain: quiet note lifted %.1f dB vs loud %.1f dB", quiet_db, loud_db);
    (void)in_rms;
    printf("solo ok (loud %+.1f dB, quiet %+.1f dB)\n", loud_db, quiet_db);
    teardown();
}

static void test_menus(void)
{
    setup(48000); assign_all(1);
    /* picking an entry sets that effect's three parameters, and nothing else */
    float fuzz_before = plug->pval[P_FUZZ], delay_mix_before = plug->pval[P_DL_MIX];
    ctl[P_DRIVE_MENU] = 2; run_ms(300, 0, 0);            /* BLUES */
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.45f) < 1e-3f && fabsf(plug->pval[P_DRIVE_TONE] - 4200.0f) < 1.0f && fabsf(plug->pval[P_DRIVE_LEVEL] - 1.0f) < 1e-3f,
          "BLUES applied: %.2f %.0f %.1f", plug->pval[P_DRIVE], plug->pval[P_DRIVE_TONE], plug->pval[P_DRIVE_LEVEL]);
    CHECK(fabsf(plug->pval[P_FUZZ] - fuzz_before) < 1e-6f && fabsf(plug->pval[P_DL_MIX] - delay_mix_before) < 1e-6f, "other effects untouched");
    CHECK(fabsf(ctl[P_DRIVE] - 0.45f) < 1e-3f, "the ports follow (web knobs turn): %.2f", ctl[P_DRIVE]);
    CHECK(!plug->fx_on[FX_DRIVE], "a list entry must never switch the effect on");
    /* turning a knob by hand sends the menu back to MANUEL */
    turn(P_ENC1, 3, 120); run_ms(300, 0, 0);
    CHECK(plug->menu_shown[FX_DRIVE] == 0 && fabsf(ctl[P_DRIVE_MENU] - 0.0f) < 1e-6f, "hand on a knob -> MANUEL (shown %d port %.0f)", plug->menu_shown[FX_DRIVE], ctl[P_DRIVE_MENU]);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.48f) < 1e-3f, "and the knob still moved the value: %.2f", plug->pval[P_DRIVE]);
    /* a web slider moved by hand does it too */
    ctl[P_FUZZ_MENU] = 2; run_ms(300, 0, 0);             /* MUR */
    CHECK(fabsf(plug->pval[P_FUZZ] - 1.0f) < 1e-3f, "MUR applied: %.2f", plug->pval[P_FUZZ]);
    ctl[P_FUZZ_TONE] = 5000; run_ms(300, 0, 0);
    CHECK(plug->menu_shown[FX_FUZZ] == 0, "hand on a web slider -> MANUEL");
    /* MANUEL itself sets nothing */
    float keep = plug->pval[P_FUZZ];
    ctl[P_FUZZ_MENU] = 0; run_ms(300, 0, 0);
    CHECK(fabsf(plug->pval[P_FUZZ] - keep) < 1e-6f, "MANUEL changes nothing: %.2f", plug->pval[P_FUZZ]);
    /* a delay entry carries its own subdivision */
    ctl[P_DELAY_MENU] = 3; run_ms(300, 0, 0);            /* CROCHE POINTEE */
    CHECK(fabsf(plug->pval[P_DL_DIV] - 1.0f) < 0.01f && fabsf(plug->pval[P_DL_FB] - 0.40f) < 1e-3f, "dotted eighth entry: div %.0f fb %.2f", plug->pval[P_DL_DIV], plug->pval[P_DL_FB]);
    printf("menus ok\n");
    teardown();
}

/* the beat is the beat: the delay divides it, the tremolo pulses on it */
static void test_subdivision(void)
{
    setup(48000); assign_all(1);
    ctl[P_DL_TIME] = 600; ctl[P_DL_FB] = 0; ctl[P_DL_MIX] = 1.0f; ctl[P_XFADE] = 0; ctl[P_DL_TAIL] = 0;
    run_ms(200, 0, 0);
    tap(P_DELAY_ON, 50); run_ms(300, 0, 0);
    /* quarter: a click comes back one beat later; eighth: half a beat */
    for (int k = 0; k < 2; ++k) {
        ctl[P_DL_DIV] = k == 0 ? 0 : 2;                  /* quarter, then eighth */
        run_ms(1500, 0, 0);                              /* let the smoothing settle */
        double expect = k == 0 ? 600.0 : 300.0;
        /* send one click and find the echo */
        silent = 1;
        memset(inbuf, 0, sizeof inbuf); inbuf[0] = 0.8f;
        run(plug, 64); mock_ms += 64 * 1000.0 / fs; mock_land();
        double t = 64 * 1000.0 / fs; double found = -1;
        for (int i = 0; i < 800 && found < 0; ++i) {
            memset(inbuf, 0, sizeof inbuf);
            run(plug, 64); mock_ms += 64 * 1000.0 / fs; mock_land();
            for (uint32_t j = 0; j < 64; ++j) if (fabsf(outbuf[j]) > 0.2f) { found = t + j * 1000.0 / fs; break; }
            t += 64 * 1000.0 / fs;
        }
        silent = 0;
        CHECK(found > 0 && fabs(found - expect) < 40.0, "%s echo at %.0f ms, expected %.0f", k == 0 ? "quarter" : "eighth", found, expect);
    }
    /* the tremolo counts pulses per BEAT, not per delay time: unchanged by div */
    ctl[P_DL_DIV] = 4; ctl[P_DELAY_ON] = 0; run_ms(100, 0, 0); ctl[P_DELAY_ON] = 1; run_ms(100, 0, 0);  /* delay off */
    ctl[P_TREM_DEPTH] = 1.0f; ctl[P_TREM_SHAPE] = 0; ctl[P_TREM_DIV] = 2;   /* 2 per beat of 600 ms = 300 ms */
    tap(P_TREM_ON, 50); run_ms(600, 0, 0);
    int low = 1, dips = 0; float pks[120];
    for (int w = 0; w < 120; ++w) { float pk; run_ms(10, &pk, 0); pks[w] = pk; }
    float mx = 0; for (int w = 0; w < 120; ++w) if (pks[w] > mx) mx = pks[w];
    for (int w = 0; w < 120; ++w) { int l = pks[w] < 0.3f * mx; if (l && !low) dips++; low = l; }
    CHECK(dips == 4, "1.2 s at 2 pulses per 600 ms beat = 4 dips, got %d (a sixteenth delay must not change it)", dips);
    printf("subdivision ok\n");
    teardown();
}

static void test_writeback(void)
{
    setup(48000); assign_all(1);
    /* an encoder step lands on the port: the web knob turns, the value is saved */
    int r0 = req_count;
    turn(P_ENC1, 10, 120); run_ms(200, 0, 0);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.6f) < 1e-3f, "sound follows the knob: %.2f", plug->pval[P_DRIVE]);
    CHECK(fabsf(ctl[P_DRIVE] - 0.6f) < 1e-3f, "the port follows the knob: %.2f", ctl[P_DRIVE]);
    CHECK(req_count > r0, "requests were made (%d)", req_count - r0);
    /* the landing of our own write is not read as a hand on the web page */
    turn(P_ENC1, 1, 120); run_ms(200, 0, 0);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.61f) < 1e-3f && fabsf(ctl[P_DRIVE] - 0.61f) < 1e-3f, "one more detent, no double step: %.2f / %.2f", plug->pval[P_DRIVE], ctl[P_DRIVE]);
    /* a slow landing (300 ms) with detents in between: no confusion either */
    land_delay_ms = 300; turn(P_ENC1, 5, 120); run_ms(600, 0, 0); land_delay_ms = 60;
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.66f) < 1e-3f && fabsf(ctl[P_DRIVE] - 0.66f) < 1e-3f, "slow landing: %.2f / %.2f", plug->pval[P_DRIVE], ctl[P_DRIVE]);
    /* a hand on the web page is still adopted */
    ctl[P_DRIVE] = 0.2f; run_ms(100, 0, 0);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.2f) < 1e-3f, "web change adopted: %.2f", plug->pval[P_DRIVE]);
    /* the tap tempo lands on delay_time */
    ctl[P_SELECT] = 4; run_ms(300, 0, 0);
    press(P_VALIDATE); run_ms(2200, 0, 0); release(P_VALIDATE); run_ms(2600, 0, 0);
    press(P_VALIDATE); run_ms(60, 0, 0); release(P_VALIDATE); run_ms(60, 0, 0);
    run_ms(500, 0, 0);
    press(P_VALIDATE); run_ms(60, 0, 0); release(P_VALIDATE); run_ms(300, 0, 0);
    CHECK(fabsf(plug->dl_time_target_ms - 620.0f) < 25.0f, "tapped %.0f", plug->dl_time_target_ms);
    CHECK(fabsf(ctl[P_DL_TIME] - plug->dl_time_target_ms) < 1.0f, "delay_time port follows the tap: %.0f", ctl[P_DL_TIME]);
    /* a host that declines: the sound still follows, only the port stays */
    ctl[P_SELECT] = 1; run_ms(300, 0, 0);   /* back on DRIVE (the tap test moved to DELAY) */
    host_declines = 1;
    turn(P_ENC1, 10, 120); run_ms(200, 0, 0);
    CHECK(fabsf(plug->pval[P_DRIVE] - 0.3f) < 1e-3f, "declined: sound still follows %.2f", plug->pval[P_DRIVE]);
    CHECK(fabsf(ctl[P_DRIVE] - 0.2f) < 1e-3f, "declined: port untouched %.2f", ctl[P_DRIVE]);
    host_declines = 0;
    printf("write-back ok (%d requests)\n", req_count);
    teardown();
}

static void test_ceiling_and_sag(void)
{
    /* the output never reaches full scale, whatever is stacked */
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    ctl[P_FUZZ_LEVEL] = 12; ctl[P_SOLO_LEVEL] = 12; ctl[P_SOLO_BODY] = 12; ctl[P_DL_MIX] = 1; ctl[P_DL_FB] = 0.9f;
    ctl[P_FUZZ_ON] = 1; ctl[P_SOLO_ON] = 1; ctl[P_DELAY_ON] = 1; run_ms(50, 0, 0);
    ctl[P_FUZZ_ON] = 0; ctl[P_SOLO_ON] = 0; ctl[P_DELAY_ON] = 0;
    sig_amp = 0.9f; float pk; run_ms(2000, &pk, 0); sig_amp = 0.1f;
    CHECK(pk <= 1.0f + 1e-6f && pk > 0.7f, "soft ceiling: peak %.3f (bends above 0.7, never beyond 1.0)", pk);
    teardown();
    /* sag: the drive reacts to a hit — the first 20 ms of a loud note are
       louder than the sustained part (bias bloom, then gain gives way) */
    setup(48000); assign_all(1); ctl[P_XFADE] = 0; ctl[P_DRIVE] = 0.8f;
    ctl[P_DRIVE_ON] = 1; run_ms(50, 0, 0); ctl[P_DRIVE_ON] = 0;
    silent = 1; run_ms(500, 0, 0); silent = 0;
    sig_amp = 0.5f;
    float attack, sustain;
    run_ms(15, &attack, 0); run_ms(300, 0, 0); run_ms(100, &sustain, 0);
    sig_amp = 0.1f;
    CHECK(attack > sustain * 1.02f, "sag: attack %.3f should exceed sustain %.3f", attack, sustain);
    printf("ceiling and sag ok (ceiling %.3f, attack/sustain %.2f)\n", pk, attack / sustain);
    teardown();
}

static void click_pair(void) { ctl[P_PAIR_MODE] = ctl[P_PAIR_MODE] > 0.5f ? 0.0f : 1.0f; run_ms(300, 0, 0); }
static void nav_next(void) { press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(250, 0, 0); }

static void test_pair(void)
{
    setup(48000); assign_all(1);
    /* one click opens the composition: lay the first down, then the second */
    click_pair();
    CHECK(plug->pair_state == PAIR_PICK1, "click opens the composition (state %d)", plug->pair_state);
    CHECK(!strcmp(surf[D_VALIDATE].label, "PICK 1"), "validate asks for the first '%s'", surf[D_VALIDATE].label);
    nav_next(); nav_next(); nav_next();                       /* DRIVE -> DELAY */
    CHECK(plug->sel == FX_DELAY, "navigation still works while composing, sel=%d", plug->sel);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    CHECK(plug->pair_state == PAIR_PICK2 && plug->pair_nav == FX_DELAY, "DELAY laid on the left (state %d nav %d)", plug->pair_state, plug->pair_nav);
    CHECK(!strcmp(surf[D_VALIDATE].label, "PICK 2"), "validate asks for the second '%s'", surf[D_VALIDATE].label);
    nav_next();                                               /* SOLO */
    tap(P_VALIDATE, 60); run_ms(400, 0, 0);
    CHECK(plug->pair_state == PAIR_LIVE && plug->pair_val == FX_SOLO, "the pair closes itself (state %d val %d)", plug->pair_state, plug->pair_val);
    CHECK(!strcmp(surf[D_NAV].label, "DELAY") && !strcmp(surf[D_VALIDATE].label, "SOLO"), "two dedicated faces '%s' / '%s'", surf[D_NAV].label, surf[D_VALIDATE].label);
    /* now each switch is its own effect, and neither navigates */
    int sel_before = plug->sel;
    press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(250, 0, 0);
    CHECK(plug->fx_on[FX_DELAY] && plug->sel == sel_before, "NAV switches DELAY and does not navigate");
    press(P_NAV); run_ms(900, 0, 0); release(P_NAV); run_ms(250, 0, 0);
    CHECK(!plug->fx_on[FX_DELAY] && plug->sel == sel_before, "even held, NAV only switches its effect");
    tap(P_VALIDATE, 60); run_ms(250, 0, 0);
    CHECK(plug->fx_on[FX_SOLO], "VALIDATE switches SOLO");
    CHECK(!strcmp(surf[D_ENC1].label, "SUSTAIN"), "the encoders follow the right-hand effect '%s'", surf[D_ENC1].label);
    /* a second click returns to navigation, cursor on the right-hand effect */
    click_pair();
    CHECK(plug->pair_state == PAIR_OFF && plug->sel == FX_SOLO, "back to navigation on SOLO (state %d sel %d)", plug->pair_state, plug->sel);
    CHECK(plug->fx_on[FX_SOLO] && !plug->fx_on[FX_DELAY], "the effects keep their state");
    /* clicking in the middle of a composition cancels without changing anything */
    ctl[P_SELECT] = 2; run_ms(200, 0, 0); ctl[P_SELECT] = 1; run_ms(300, 0, 0);
    CHECK(plug->sel == FX_DRIVE, "back on DRIVE, sel=%d", plug->sel);
    click_pair(); nav_next();
    CHECK(plug->pair_state == PAIR_PICK1, "composing again");
    click_pair();
    CHECK(plug->pair_state == PAIR_OFF && plug->sel == FX_DRIVE, "cancelled, cursor back where it was (sel=%d)", plug->sel);
    printf("pair ok\n");
    teardown();
}

static void test_tuner(void)
{
    setup(48000); assign_all(1);
    /* TUNER is the seventh position: a mode, never a mark in the state row */
    ctl[P_SELECT] = 10; run_ms(400, 0, 0);
    CHECK(plug->sel == SLOT_TUNER, "ninth slot, sel=%d", plug->sel);
    CHECK(!strcmp(surf[D_NAV].label, "TUNER") && !strcmp(surf[D_VALIDATE].value, "START"), "faces before launch '%s' / '%s'", surf[D_NAV].label, surf[D_VALIDATE].value);
    CHECK(!strcmp(surf[D_NAV].value, "TUNE"), "on the tuner slot NAV says so ('%s')", surf[D_NAV].value);
    /* VALIDATE launches it; the tuner then owns both faces */
    tap(P_VALIDATE, 60); run_ms(400, 0, 0);
    CHECK(plug->tuner_on, "tuner running");
    CHECK(!strcmp(surf[D_VALIDATE].label, "TUNER"), "validate face '%s'", surf[D_VALIDATE].label);
    /* feed a real E2 (82.41 Hz) and let the core name it */
    sig_hz = 82.41f; sig_amp = 0.25f;
    run_ms(1500, 0, 0);
    sig_hz = 220.0f; sig_amp = 0.1f;
    CHECK(tuner_note_midi(plug->tuner) == 40, "E2 named (midi %d)", tuner_note_midi(plug->tuner));
    CHECK(fabsf(plug->tun_cents) < 12.0f, "and in tune within 12 cents (%.1f)", plug->tun_cents);
    CHECK(tuner_is_muted(plug->tuner), "the tuner starts muted, so its led speaks");
    CHECK(surf[D_NAV].led == LV2_HMI_LED_Colour_Green || surf[D_NAV].led == LV2_HMI_LED_Colour_Yellow ||
          surf[D_NAV].led == LV2_HMI_LED_Colour_Red, "the led carries the tuning (%d)", surf[D_NAV].led);
    /* the three bars: in tune -> the middle one, or all three when dead on */
    CHECK(surf[D_ENC2].indicator > 0.9f, "the middle bar is full when in tune (%.2f)", surf[D_ENC2].indicator);
    CHECK(!surf[D_NAV].blinking && !surf[D_VALIDATE].blinking, "nothing blinks (v17)");
    /* VALIDATE mutes and unmutes while it runs */
    int muted_before = tuner_is_muted(plug->tuner);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    CHECK(tuner_is_muted(plug->tuner) != muted_before, "VALIDATE toggles the mute");
    CHECK(plug->tuner_on, "and does not leave the tuner");
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    CHECK(tuner_is_muted(plug->tuner) == muted_before, "and back");
    /* NAV leaves, sound returns */
    tap(P_NAV, 60); run_ms(300, 0, 0);
    CHECK(!plug->tuner_on, "NAV leaves the tuner");
    float pk; run_ms(300, &pk, 0);
    CHECK(pk > 0.05f, "the sound is back (%.3f)", pk);
    /* leaving by the encoder works too */
    ctl[P_SELECT] = 10; run_ms(300, 0, 0);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    CHECK(plug->tuner_on, "running again");
    ctl[P_SELECT] = 1; run_ms(300, 0, 0);
    CHECK(!plug->tuner_on && plug->sel == FX_DRIVE, "the encoder leaves it too");
    printf("tuner ok\n");
    teardown();
}

static void test_bars_and_doors(void)
{
    setup(48000); assign_all(1);
    /* --- the foot door of the pair mode: VALIDATE held 2 s, with a popup --- */
    long p0 = popup.count;
    press(P_VALIDATE); run_ms(2200, 0, 0);
    CHECK(plug->pair_state == PAIR_PICK1, "VALIDATE held 2 s opens the pair mode (state %d)", plug->pair_state);
    run_ms(500, 0, 0);            /* the popup waits for the faces to be flushed first */
    CHECK(popup.count == p0 + 1 && !strcmp(popup.body, "PAIR"), "and says so: '%s'", popup.body);
    release(P_VALIDATE); run_ms(2600, 0, 0);
    CHECK(plug->pair_state == PAIR_PICK1 && !plug->fx_on[FX_DRIVE], "the release neither closes it nor toggles anything");
    /* compose, then leave by the same door */
    tap(P_VALIDATE, 60); run_ms(200, 0, 0);
    press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(200, 0, 0);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    CHECK(plug->pair_state == PAIR_LIVE, "pair composed (state %d)", plug->pair_state);
    p0 = popup.count;
    press(P_VALIDATE); run_ms(2200, 0, 0);
    CHECK(plug->pair_state == PAIR_OFF, "VALIDATE held 2 s closes it");
    run_ms(500, 0, 0);
    CHECK(popup.count == p0 + 1 && !strcmp(popup.body, "NAV"), "and says so: '%s'", popup.body);
    release(P_VALIDATE); run_ms(2600, 0, 0);

    /* --- in pair mode the encoders follow the LAST switch pressed --- */
    ctl[P_SELECT] = 2; run_ms(200, 0, 0); ctl[P_SELECT] = 1; run_ms(300, 0, 0);
    click_pair();
    tap(P_VALIDATE, 60); run_ms(200, 0, 0);                 /* DRIVE on the left */
    ctl[P_SELECT] = 4; run_ms(300, 0, 0);
    tap(P_VALIDATE, 60); run_ms(400, 0, 0);                 /* DELAY on the right */
    CHECK(plug->pair_state == PAIR_LIVE && plug->pair_nav == FX_DRIVE && plug->pair_val == FX_DELAY, "pair DRIVE + DELAY");
    run_ms(1200, 0, 0);
    CHECK(!strcmp(surf[D_ENC1].label, "FEEDBACK"), "the encoders start on the one just laid down ('%s')", surf[D_ENC1].label);
    press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(1200, 0, 0);
    CHECK(!strcmp(surf[D_ENC1].label, "DRIVE"), "pressing NAV moves them to its effect ('%s')", surf[D_ENC1].label);
    tap(P_VALIDATE, 60); run_ms(1200, 0, 0);
    CHECK(!strcmp(surf[D_ENC1].label, "FEEDBACK"), "pressing VALIDATE moves them back ('%s')", surf[D_ENC1].label);
    click_pair(); run_ms(300, 0, 0);

    /* --- the tuner's three bars --- */
    ctl[P_SELECT] = 10; run_ms(300, 0, 0);
    tap(P_VALIDATE, 60); run_ms(400, 0, 0);
    CHECK(plug->tuner_on, "tuner running");
    silent = 1; run_ms(2500, 0, 0); silent = 0;      /* nothing played at all */
    CHECK(surf[D_ENC1].indicator < 0.1f && surf[D_ENC2].indicator < 0.1f && surf[D_ENC3].indicator < 0.1f,
          "nothing heard: all three bars empty (%.2f %.2f %.2f)", surf[D_ENC1].indicator, surf[D_ENC2].indicator, surf[D_ENC3].indicator);
    /* a flat A2 (108 Hz sits well under 110): the left bar fills alone */
    sig_hz = 108.0f; sig_amp = 0.25f; run_ms(2500, 0, 0);
    CHECK(plug->tun_cents < -4.0f, "reading flat (%.1f cents)", plug->tun_cents);
    CHECK(surf[D_ENC1].indicator > 0.9f && surf[D_ENC2].indicator < 0.1f && surf[D_ENC3].indicator < 0.1f,
          "flat: only the left bar (%.2f %.2f %.2f)", surf[D_ENC1].indicator, surf[D_ENC2].indicator, surf[D_ENC3].indicator);
    /* a sharp A2: the right bar alone */
    sig_hz = 112.0f; run_ms(2500, 0, 0);
    CHECK(plug->tun_cents > 4.0f, "reading sharp (%.1f cents)", plug->tun_cents);
    CHECK(surf[D_ENC3].indicator > 0.9f && surf[D_ENC1].indicator < 0.1f,
          "sharp: only the right bar (%.2f %.2f)", surf[D_ENC1].indicator, surf[D_ENC3].indicator);
    /* dead on: all three */
    sig_hz = 110.0f; run_ms(3000, 0, 0);
    CHECK(surf[D_ENC1].indicator > 0.9f && surf[D_ENC2].indicator > 0.9f && surf[D_ENC3].indicator > 0.9f,
          "dead on: all three full (%.2f %.2f %.2f)", surf[D_ENC1].indicator, surf[D_ENC2].indicator, surf[D_ENC3].indicator);
    sig_hz = 220.0f; sig_amp = 0.1f;
    printf("bars and doors ok\n");
    teardown();
}

static void test_octave(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    /* a 220 Hz note through the octaver comes out with strong energy at 110 */
    ctl[P_OCT_MIX] = 1.0f; ctl[P_OCT_SPLIT] = 600; ctl[P_OCT_TONE] = 2000;
    sig_hz = 220.0f; sig_amp = 0.3f;
    run_ms(400, 0, 0);
    ctl[P_OCT_ON] = 1; run_ms(60, 0, 0); ctl[P_OCT_ON] = 0; run_ms(1500, 0, 0);
    CHECK(plug->fx_on[FX_OCTAVE], "octave on");
    CHECK(plug->oct.period > 190.0f && plug->oct.period < 250.0f, "the tracker locks 220 Hz (period %.0f, expected ~218)", plug->oct.period);
    /* measure the two partials by projection */
    double c110 = 0, s110 = 0, c220 = 0, s220 = 0; long n = 0;
    for (int k = 0; k < 40; ++k) {
        for (uint32_t i = 0; i < 128; ++i) { inbuf[i] = sig_amp * (float)sin(phase); phase += 2 * M_PI * sig_hz / fs; }
        run(plug, 128); mock_ms += 128 * 1000.0 / fs; mock_land();
        for (uint32_t i = 0; i < 128; ++i, ++n) {
            double t = 2 * M_PI * n / fs;
            c110 += outbuf[i] * cos(110.0 * t); s110 += outbuf[i] * sin(110.0 * t);
            c220 += outbuf[i] * cos(220.0 * t); s220 += outbuf[i] * sin(220.0 * t);
        }
    }
    double a110 = sqrt(c110 * c110 + s110 * s110) / n, a220 = sqrt(c220 * c220 + s220 * s220) / n;
    CHECK(a110 > 0.02, "the octave below is really there (%.3f)", a110);
    CHECK(a110 > a220 * 0.5, "and it holds its own against the note (%.3f vs %.3f)", a110, a220);
    /* the split: a note above it must pass untouched */
    ctl[P_OCT_SPLIT] = 150; run_ms(1200, 0, 0);
    double c2 = 0, s2 = 0; n = 0;
    for (int k = 0; k < 30; ++k) {
        for (uint32_t i = 0; i < 128; ++i) { inbuf[i] = sig_amp * (float)sin(phase); phase += 2 * M_PI * sig_hz / fs; }
        run(plug, 128); mock_ms += 128 * 1000.0 / fs; mock_land();
        for (uint32_t i = 0; i < 128; ++i, ++n) {
            double t = 2 * M_PI * n / fs;
            c2 += outbuf[i] * cos(110.0 * t); s2 += outbuf[i] * sin(110.0 * t);
        }
    }
    double a110b = sqrt(c2 * c2 + s2 * s2) / n;
    CHECK(a110b < a110 * 0.5, "a 150 Hz split keeps a 220 Hz note out of the octaver (%.3f -> %.3f)", a110, a110b);
    /* his two other voices (BUILD54): the octave must be there too */
    ctl[P_OCT_SPLIT] = 600;
    for (int v = 1; v <= 3; ++v) {
        ctl[P_OCT_VOICE] = (float)v; run_ms(1500, 0, 0);
        double cv = 0, sv = 0, cn = 0, sn = 0; long nv = 0;
        for (int k = 0; k < 40; ++k) {
            for (uint32_t i = 0; i < 128; ++i) { inbuf[i] = sig_amp * (float)sin(phase); phase += 2 * M_PI * sig_hz / fs; }
            run(plug, 128); mock_ms += 128 * 1000.0 / fs; mock_land();
            for (uint32_t i = 0; i < 128; ++i, ++nv) {
                double t = 2 * M_PI * nv / fs;
                cv += outbuf[i] * cos(110.0 * t); sv += outbuf[i] * sin(110.0 * t);
                cn += outbuf[i] * cos(220.0 * t); sn += outbuf[i] * sin(220.0 * t);
                CHECK(outbuf[i] == outbuf[i] && outbuf[i] < 4.0f && outbuf[i] > -4.0f, "voice %d: sane output", v);
            }
        }
        double av = sqrt(cv * cv + sv * sv) / nv;
        CHECK(av > 0.01, "voice %s: the octave below is there (%.3f)", v == 1 ? "VINTAGE" : v == 2 ? "SYNTH" : "SPLICE", av);
        printf("  voice %d: sub %.3f\n", v, av);
    }
    ctl[P_OCT_VOICE] = 0;
    /* the pad and the volume do not blow up */
    ctl[P_OCT_PAD] = 1.0f; ctl[P_OCT_VOLUME] = 12.0f; run_ms(1500, 0, 0);
    { float pk = 0; for (int k = 0; k < 20; ++k) { run_ms(10, 0, 0); for (uint32_t i = 0; i < 128; ++i) { float a = outbuf[i] < 0 ? -outbuf[i] : outbuf[i]; if (a > pk) pk = a; } }
      CHECK(pk > 0.05f && pk < 8.0f, "pad + volume: loud but sane (peak %.2f)", pk); }
    ctl[P_OCT_PAD] = 0; ctl[P_OCT_VOLUME] = 0;
    /* the Tap footswitch: two presses 500 ms apart */
    tap(P_TAP, 60); run_ms(440, 0, 0); tap(P_TAP, 60); run_ms(100, 0, 0);
    CHECK(plug->dl_time_target_ms > 480 && plug->dl_time_target_ms < 520, "Tap sets the delay time (%.0f ms)", plug->dl_time_target_ms);
    sig_hz = 220.0f; sig_amp = 0.1f;
    printf("octave ok (sub %.3f, note %.3f)\n", a110, a220);
    teardown();
}

static void test_hold_announce(void)
{
    setup(48000); assign_all(1);
    /* NAV announces nothing at all: half a second is too short to read */
    press(P_NAV); run_ms(350, 0, 0);
    CHECK(!strcmp(surf[D_NAV].label, "DRIVE"), "NAV keeps its face while held ('%s')", surf[D_NAV].label);
    run_ms(400, 0, 0);
    CHECK(plug->sel == SLOT_TUNER, "and it fires at the threshold, sel=%d", plug->sel);
    release(P_NAV); run_ms(300, 0, 0);

    /* VALIDATE: the word names WHICH door, so the foot reads instead of counting */
    ctl[P_SELECT] = 2; run_ms(200, 0, 0); ctl[P_SELECT] = 1; run_ms(400, 0, 0);
    press(P_VALIDATE); run_ms(1100, 0, 0);
    CHECK(!strcmp(surf[D_VALIDATE].label, "PAIR"), "on a plain effect it announces the pair ('%s')", surf[D_VALIDATE].label);
    release(P_VALIDATE); run_ms(400, 0, 0);
    CHECK(plug->pair_state == PAIR_OFF, "released before the door: nothing happened");
    CHECK(strcmp(surf[D_VALIDATE].label, "PAIR") != 0, "and the announcement is gone ('%s')", surf[D_VALIDATE].label);
    /* on DELAY the very same gesture announces the tempo instead */
    ctl[P_SELECT] = 4; run_ms(300, 0, 0);
    press(P_VALIDATE); run_ms(1100, 0, 0);
    CHECK(!strcmp(surf[D_VALIDATE].label, "TEMPO"), "on DELAY it announces the tempo ('%s')", surf[D_VALIDATE].label);
    run_ms(1200, 0, 0);
    CHECK(plug->tap_mode, "and the door opens on time");
    release(P_VALIDATE); run_ms(400, 0, 0);
    /* a short press never announces anything */
    press(P_NAV); run_ms(60, 0, 0); release(P_NAV); run_ms(300, 0, 0);
    CHECK(strcmp(surf[D_NAV].label, "BEFORE") != 0, "a short press announces nothing ('%s')", surf[D_NAV].label);
    printf("hold announce ok\n");
    teardown();
}

static void test_announce(void)
{
    setup(48000); assign_all(1);
    /* NAV: at 45 % of the 500 ms hold the switch says where it is going, and
       a track fills under the word; encoder 2 lends its bar */
    /* NAV announces NOTHING: half a second is too short to read, the word
       would arrive and leave before the eye caught it */
    press(P_NAV); run_ms(350, 0, 0);
    CHECK(plug->hold_what == HOLD_NONE, "nav never announces (what=%d)", plug->hold_what);
    CHECK(!strcmp(surf[D_NAV].label, "DRIVE"), "and keeps its normal face ('%s')", surf[D_NAV].label);
    run_ms(300, 0, 0);
    CHECK(plug->sel == SLOT_TUNER, "the gesture still fires (sel=%d)", plug->sel);
    CHECK(plug->hold_what == HOLD_NONE, "still nothing announced");
    release(P_NAV); run_ms(300, 0, 0);

    /* VALIDATE: the word tells which of the two doors is coming */
    ctl[P_SELECT] = 2; run_ms(300, 0, 0); ctl[P_SELECT] = 1; run_ms(600, 0, 0);
    press(P_VALIDATE); run_ms(1100, 0, 0);
    CHECK(plug->hold_what == HOLD_PAIR && !strcmp(surf[D_VALIDATE].label, "PAIR"), "on DRIVE the door is the pair ('%s')", surf[D_VALIDATE].label);
    CHECK(strchr(surf[D_VALIDATE].value, '=') && strchr(surf[D_VALIDATE].value, '.'), "the track is part full ('%s')", surf[D_VALIDATE].value);
    CHECK(!strcmp(surf[D_ENC2].label, "PAIR") && surf[D_ENC2].indicator > 0.05f && surf[D_ENC2].indicator < 0.95f,
          "encoder 2 lends its bar (%.2f)", surf[D_ENC2].indicator);
    release(P_VALIDATE); run_ms(300, 0, 0);
    CHECK(plug->hold_what == HOLD_NONE, "letting go clears it");
    CHECK(plug->pair_state == PAIR_OFF, "and nothing opened");
    ctl[P_SELECT] = 4; run_ms(300, 0, 0);
    press(P_VALIDATE); run_ms(1100, 0, 0);
    CHECK(plug->hold_what == HOLD_TEMPO && !strcmp(surf[D_VALIDATE].label, "TEMPO"), "on DELAY it is the tempo ('%s')", surf[D_VALIDATE].label);
    release(P_VALIDATE); run_ms(400, 0, 0);
    printf("announce ok\n");
    teardown();
}

static void test_fx_switch_hold(void)
{
    setup(48000); assign_all(1);
    /* a short press on a dedicated switch still just toggles */
    tap(P_TREM_ON, 60); run_ms(300, 0, 0);
    CHECK(plug->fx_on[FX_TREM] && plug->sel == FX_DRIVE, "short press toggles and does not move the cursor (sel=%d)", plug->sel);
    /* held: it points its effect, so the encoders land on it */
    press(P_TREM_ON); run_ms(700, 0, 0);
    CHECK(plug->sel == FX_TREM, "held, it also points its own effect (sel=%d)", plug->sel);
    CHECK(!plug->fx_on[FX_TREM], "the press toggled it as usual (it was on, now off)");
    release(P_TREM_ON); run_ms(600, 0, 0);
    CHECK(plug->sel == FX_TREM, "and it stays pointed");
    CHECK(!strcmp(surf[D_ENC1].label, "DEPTH"), "the encoders are on the tremolo ('%s')", surf[D_ENC1].label);
    /* and it works from the tuner too */
    ctl[P_SELECT] = 10; run_ms(300, 0, 0);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    CHECK(plug->tuner_on, "tuner running");
    press(P_FUZZ_ON); run_ms(700, 0, 0); release(P_FUZZ_ON); run_ms(700, 0, 0);
    CHECK(!plug->tuner_on && plug->sel == FX_FUZZ, "a held switch leaves the tuner and points its effect (sel=%d)", plug->sel);
    printf("fx switch hold ok\n");
    teardown();
}

static void test_cpu_meter(void)
{
    setup(48000); assign_all(1);
    /* everything on: the floor is the ceiling, as it should be on stage */
    ctl[P_OCT_ON] = 1; ctl[P_FUZZ_ON] = 1; ctl[P_DRIVE_ON] = 1; ctl[P_SOLO_ON] = 1;
    ctl[P_CHORUS_ON] = 1; ctl[P_TREM_ON] = 1; ctl[P_DELAY_ON] = 1;
    run_ms(60, 0, 0);
    ctl[P_OCT_ON] = 0; ctl[P_FUZZ_ON] = 0; ctl[P_DRIVE_ON] = 0; ctl[P_SOLO_ON] = 0;
    ctl[P_CHORUS_ON] = 0; ctl[P_TREM_ON] = 0; ctl[P_DELAY_ON] = 0;
    run_ms(3000, 0, 0);
    float busy = ctl[P_CPU_OUT];
    /* the reliable side: on the TUNER slot, before it is launched, the three
       encoders carry the cost — no new port needs to be connected for that */
    /* the cost is no longer forced on the tuner slot: it is on demand only */
    ctl[P_CPU_SHOW] = 1; run_ms(2000, 0, 0);
    CHECK(!strcmp(surf[D_ENC4].label, "CPU"), "the switch shows the cost ('%s')", surf[D_ENC4].label);
    CHECK(!strcmp(surf[D_ENC6].value, "128"), "and the block size ('%s')", surf[D_ENC6].value);
    ctl[P_CPU_SHOW] = 0; run_ms(1200, 0, 0);
    ctl[P_SELECT] = 10; run_ms(2000, 0, 0);
    tap(P_VALIDATE, 60); run_ms(2000, 0, 0);
    CHECK(plug->tuner_on, "the tuner runs");
    tap(P_NAV, 60); run_ms(300, 0, 0);
    ctl[P_SELECT] = 1; run_ms(2000, 0, 0);

    /* and the switch does it from anywhere */
    ctl[P_CPU_SHOW] = 1; run_ms(2000, 0, 0);
    CHECK(!strcmp(surf[D_ENC4].label, "CPU") && !strcmp(surf[D_ENC4].unit, "US"), "enc4 shows the microseconds ('%s'/'%s')", surf[D_ENC4].label, surf[D_ENC4].unit);
    CHECK(!strcmp(surf[D_ENC5].label, "LOAD") && !strcmp(surf[D_ENC5].unit, "PCT"), "enc5 shows the share ('%s'/'%s')", surf[D_ENC5].label, surf[D_ENC5].unit);
    CHECK(!strcmp(surf[D_ENC6].label, "BLOCK") && !strcmp(surf[D_ENC6].value, "128"), "enc6 shows the block size ('%s'/'%s')", surf[D_ENC6].label, surf[D_ENC6].value);
    CHECK(atoi(surf[D_ENC4].value) > 0, "and the figure is not zero ('%s')", surf[D_ENC4].value);
    CHECK(surf[D_ENC5].indicator >= 0.0f && surf[D_ENC5].indicator <= 1.0f, "the bar stays in range (%.2f)", surf[D_ENC5].indicator);
    ctl[P_CPU_SHOW] = 0; run_ms(800, 0, 0);
    /* the cursor is on the tuner slot here, which shows the cost anyway */
    CHECK(busy > 0.0f, "the meter reads something (%.1f us)", busy);
    CHECK(busy < 20000.0f, "and stays in its declared range (%.1f us)", busy);
    /* a block of 128 at 48 kHz lasts 2667 us: anything near that would be a
       plugin that cannot keep up, so the meter must read well under it */
    CHECK(busy < 2666.0f, "and well under one block's worth of time (%.1f us)", busy);
    printf("cpu meter ok (%.0f us per 128-sample block, all seven on)\n", busy);
    teardown();
}

static void test_amp(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    /* the AMP slot: a cursor position, never a mark in the state row */
    ctl[P_SELECT] = 8; run_ms(900, 0, 0);
    CHECK(plug->sel == SLOT_AMP, "eighth slot is the amp, sel=%d", plug->sel);
    CHECK(!strcmp(surf[D_NAV].label, "FENDER") && !strcmp(surf[D_NAV].value, "AMP"),
          "nav names the amp without eating a mark ('%s'/'%s')", surf[D_NAV].label, surf[D_NAV].value);
    CHECK(strlen(surf[D_SELECT].value) == 7, "the state row still holds seven effects ('%s')", surf[D_SELECT].value);
    CHECK(!strcmp(surf[D_ENC1].label, "GAIN") && !strcmp(surf[D_ENC2].label, "MASTER") && !strcmp(surf[D_ENC3].label, "MID"),
          "its three encoders ('%s'/'%s'/'%s')", surf[D_ENC1].label, surf[D_ENC2].label, surf[D_ENC3].label);
    /* VALIDATE switches the amp itself */
    tap(P_VALIDATE, 60); run_ms(600, 0, 0);
    CHECK(plug->amp_on, "validate switches the amp on");
    CHECK(!strcmp(surf[D_VALIDATE].value, "ON"), "and says so ('%s')", surf[D_VALIDATE].value);
    /* the cabinet's shape, measured with the amp kept clean — a saturated
       stage compresses everything towards the same level and would hide it */
    ctl[P_AMP_GAIN] = 0.0f; ctl[P_AMP_MASTER] = 0.25f; run_ms(400, 0, 0);
    sig_hz = 220.0f; sig_amp = 0.02f;
    run_ms(600, 0, 0);
    float pk_mid; run_ms(300, &pk_mid, 0);
    sig_hz = 7000.0f; run_ms(600, 0, 0);
    float pk_top; run_ms(300, &pk_top, 0);
    (void)pk_mid;   /* 220 Hz is not the reference: the response peaks higher up */
    /* cabinet off lets the top back through */
    ctl[P_AMP_CAB] = 4; run_ms(900, 0, 0);   /* CAB_OFF is now 4: four cabinets */
    float pk_nocab; run_ms(300, &pk_nocab, 0);
    CHECK(pk_nocab > pk_top * 2.0f, "the cabinet cuts 7 kHz by at least 6 dB (%.1f dB)", 20*log10(pk_nocab/pk_top));
    ctl[P_AMP_CAB] = 0; ctl[P_AMP_GAIN] = 0.35f;
    sig_hz = 220.0f; sig_amp = 0.1f;
    tap(P_VALIDATE, 60); run_ms(600, 0, 0);
    CHECK(!plug->amp_on, "and off again");
    printf("amp ok (7 kHz %.1f dB under 220 Hz, cabinet off gains %.1f dB)\n", 20*log10(pk_top/pk_mid), 20*log10(pk_nocab/pk_top));
    teardown();
}

static void test_chain_setup(void)
{
    setup(48000); assign_all(1);
    /* page 2 on a plain effect: encoder 4 picks a setting, 5 sets it,
       6 takes the effect in or out of the chain */
    ctl[P_SELECT] = 4; run_ms(1500, 0, 0);            /* DELAY has extras */
    /* the title carries the setting's NAME, the position goes underneath */
    CHECK(!strcmp(surf[D_ENC4].label, "SOUND") && !strcmp(surf[D_ENC4].unit, "1/6"),
          "encoder 4 names the setting and its place ('%s'/'%s')", surf[D_ENC4].label, surf[D_ENC4].unit);
    CHECK(!strcmp(surf[D_ENC5].value, "MANUAL"), "and a named value shows its name ('%s')", surf[D_ENC5].value);
    ctl[P_ENC4] += 0.01f; run_ms(900, 0, 0);
    CHECK(!strcmp(surf[D_ENC5].label, "TAIL"), "turning 4 moves to the next ('%s')", surf[D_ENC5].label);
    ctl[P_ENC4] += 0.01f; run_ms(900, 0, 0);
    CHECK(!strcmp(surf[D_ENC5].label, "TONE"), "and the next ('%s')", surf[D_ENC5].label);
    float before = plug->pval[P_DL_TONE];
    ctl[P_ENC5] += 0.01f; run_ms(600, 0, 0);
    CHECK(plug->pval[P_DL_TONE] > before, "and 5 really sets it (%.0f -> %.0f)", before, plug->pval[P_DL_TONE]);
    /* encoder 6 takes DELAY out of the chain */
    ctl[P_ENC6] -= 0.01f; run_ms(900, 0, 0);
    CHECK(!plug->fx_live[FX_DELAY] && !slot_visible(plug, FX_DELAY), "encoder 6 takes it out of the chain");
    ctl[P_SELECT] = 1; run_ms(1500, 0, 0);
    CHECK(strlen(surf[D_NAV].value) == 7 && surf[D_NAV].value[FX_DELAY] == '-',
          "seven cells, DELAY marked out ('%s')", surf[D_NAV].value);
    int seen = 0;
    for (int k = 0; k < N_SLOT; ++k) {
        press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(250, 0, 0);
        if (plug->sel == FX_DELAY) seen = 1;
    }
    CHECK(!seen, "and the cursor never stops on it");
    /* a slot with no extra setting lends 4 and 5 to the chain instead */
    ctl[P_SELECT] = 10; run_ms(1500, 0, 0);            /* the tuner */
    CHECK(!strcmp(surf[D_ENC4].label, "EFFECT"), "with nothing to set, 4 names an effect ('%s')", surf[D_ENC4].label);
    run_ms(1200, 0, 0);
    CHECK(!strcmp(surf[D_ENC5].label, "CYCLE"), "and 5 shows or hides it ('%s')", surf[D_ENC5].label);
    while (plug->cfg_fx != FX_DELAY) { ctl[P_ENC4] += 0.01f; run_ms(200, 0, 0); }
    ctl[P_ENC6] += 0.01f; run_ms(900, 0, 0);
    CHECK(plug->fx_live[FX_DELAY] && plug->fx_shown[FX_DELAY], "and it comes back whole");
    printf("chain setup ok\n");
    teardown();
}

static void test_amp_gate(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    ctl[P_SELECT] = 8; run_ms(900, 0, 0);
    tap(P_VALIDATE, 60); run_ms(600, 0, 0);          /* amp on */
    ctl[P_AMP_GATE_DB] = -46.0f; run_ms(600, 0, 0);            /* the old 0.6 */
    /* playing: the gate is open */
    sig_amp = 0.2f; float loud; run_ms(700, &loud, 0);
    CHECK(loud > 0.05f, "the gate is open while playing (%.3f)", loud);
    /* a whisper of hiss well under the threshold: it closes */
    sig_amp = 0.0008f; run_ms(1500, 0, 0);
    float hiss; run_ms(400, &hiss, 0);
    CHECK(hiss < loud * 0.05f, "and shuts on hiss (%.5f vs %.3f)", hiss, loud);
    /* it opens again at once when you play */
    sig_amp = 0.2f; run_ms(120, 0, 0);
    float back; run_ms(200, &back, 0);
    CHECK(back > loud * 0.5f, "and opens again at once (%.3f)", back);
    /* gate at 0 never touches anything */
    ctl[P_AMP_GATE_DB] = -80.0f; run_ms(600, 0, 0);
    sig_amp = 0.0008f; run_ms(1500, 0, 0);
    float open_hiss; run_ms(400, &open_hiss, 0);
    CHECK(open_hiss > hiss * 3.0f, "at zero it never gates (%.5f vs %.5f)", open_hiss, hiss);
    sig_amp = 0.1f;
    printf("amp gate ok (playing %.3f, hiss %.5f)\n", loud, hiss);
    teardown();
}

static void test_reverb(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    sig_hz = 220.0f; sig_amp = 0.1f;
    /* its slot sits after the amp, before the tuner, with no mark */
    ctl[P_SELECT] = 9; run_ms(1200, 0, 0);
    CHECK(plug->sel == SLOT_REVERB, "the reverb slot, sel=%d", plug->sel);
    CHECK(!strcmp(surf[D_ENC1].label, "DECAY") && !strcmp(surf[D_ENC2].label, "MIX") && !strcmp(surf[D_ENC3].label, "LEVEL"),
          "a plain reverb's knobs on page 1 ('%s'/'%s'/'%s')", surf[D_ENC1].label, surf[D_ENC2].label, surf[D_ENC3].label);
    CHECK(!strcmp(surf[D_ENC4].label, "SOUND") && !strcmp(surf[D_ENC5].value, "MANUAL"),
          "its sound list heads page 2 ('%s'/'%s')", surf[D_ENC4].label, surf[D_ENC5].value);
    /* a preset sets the four, and never the octave */
    ctl[P_RV_MENU] = 2; run_ms(600, 0, 0);
    CHECK(fabsf(plug->pval[P_RV_DECAY] - 0.55f) < 0.01f && plug->pval[P_RV_SHIMMER] < 0.01f,
          "SALLE applied, shimmer untouched (decay %.2f shimmer %.2f)", plug->pval[P_RV_DECAY], plug->pval[P_RV_SHIMMER]);
    /* off, it changes nothing */
    float dry; run_ms(400, &dry, 0);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    CHECK(plug->rev_on, "validate switches it on");
    /* a click leaves a tail behind it */
    ctl[P_RV_MIX] = 0.5f; ctl[P_RV_DECAY] = 0.8f; run_ms(300, 0, 0);
    sig_amp = 0.3f; run_ms(80, 0, 0);
    sig_amp = 0.0f; run_ms(150, 0, 0);
    float tail; run_ms(300, &tail, 0);
    CHECK(tail > 0.005f, "a tail rings after the note stops (%.4f)", tail);
    /* it dies away, it never runs away */
    run_ms(8000, 0, 0);
    float later; run_ms(300, &later, 0);
    CHECK(later < tail * 0.5f, "and dies away (%.4f -> %.4f)", tail, later);
    /* every knob up: the old version hummed here for ever. It must die away. */
    ctl[P_RV_SHIMMER] = 1.0f; ctl[P_RV_DECAY] = 1.0f; ctl[P_RV_MIX] = 1.0f;
    ctl[P_RV_DAMPING] = 1.0f; ctl[P_RV_TONE] = 1.0f; run_ms(400, 0, 0);
    sig_amp = 0.3f; run_ms(200, 0, 0); sig_amp = 0.0f;
    float peak = 0.0f;
    for (int i = 0; i < 8; ++i) { float pk; run_ms(250, &pk, 0); if (pk > peak) peak = pk; }
    run_ms(22000, 0, 0);
    float hum; run_ms(500, &hum, 0);
    CHECK(hum < 0.001f, "with everything up it still dies away, no hum (%.5f after 24 s)", hum);
    sig_amp = 0.1f;
    printf("reverb ok (tail %.4f, later %.4f, peak %.3f, after 24 s at full %.5f)\n", tail, later, peak, hum);
    teardown();
}

static unsigned char st_blob[sizeof(MfxImage) + 64];
static size_t st_blen;
static uint32_t st_btype;
static LV2_State_Status st_store(LV2_State_Handle h, uint32_t key, const void *v, size_t sz, uint32_t type, uint32_t f)
{ (void)h; (void)key; (void)f; if (sz > sizeof st_blob) return LV2_STATE_ERR_UNKNOWN;
  memcpy(st_blob, v, sz); st_blen = sz; st_btype = type; return LV2_STATE_SUCCESS; }
static const void *st_retrieve(LV2_State_Handle h, uint32_t key, size_t *sz, uint32_t *type, uint32_t *f)
{ (void)h; (void)key; *sz = st_blen; *type = st_btype; *f = 0; return st_blob; }

static void test_state(void)
{
    /* what matters: set things on the pedal, save, start a fresh one from the
       saved image, and find it all back — without the host's help */
    setup(48000); assign_all(1);
    ctl[P_SELECT] = 8; run_ms(900, 0, 0);                       /* the amp slot */
    press(P_VALIDATE); run_ms(1000, 0, 0); release(P_VALIDATE); run_ms(300, 0, 0);
    tap(P_VALIDATE, 60); run_ms(500, 0, 0);                     /* -> MARSHALL */
    for (int i = 0; i < 8; ++i) { ctl[P_ENC2] -= 0.01f; run_ms(150, 0, 0); }   /* its master */
    const int cur = plug->amp_cur;
    const float mst = plug->amp_set[cur][1];
    plug->amp_set[AMP_TWEED][0] = 0.77f;                        /* another amp, not playing */
    tap(P_FUZZ_ON, 50); run_ms(300, 0, 0);
    tap(P_CHON_OCT, 60); run_ms(400, 0, 0);         /* out of the chain, through its switch */
    plug->rev_on = true;

    /* the host saves */
    const LV2_State_Interface *si = (const LV2_State_Interface *)descriptor.extension_data(LV2_STATE__interface);
    CHECK(si && si->save, "the plugin offers state:interface");
    si->save(plug, st_store, NULL, 0, NULL);
    CHECK(st_blen == sizeof(MfxImage), "it saved a whole image (%zu bytes)", st_blen);
    teardown();

    /* a fresh pedal, ports back to their defaults, then the host restores */
    setup(48000); assign_all(1);
    si->restore(plug, st_retrieve, NULL, 0, NULL);
    run_ms(900, 0, 0);
    CHECK(plug->amp_cur == cur, "the amp chosen at the foot comes back (%d)", plug->amp_cur);
    CHECK(fabsf(plug->amp_set[cur][1] - mst) < 0.001f, "with its own master (%.2f)", plug->amp_set[cur][1]);
    CHECK(fabsf(plug->amp_set[AMP_TWEED][0] - 0.77f) < 0.001f, "and an amp that was not playing keeps its settings too");
    CHECK(plug->fx_on[FX_FUZZ], "the effects that were on are on");
    CHECK(!plug->fx_live[FX_OCTAVE], "what was taken out of the chain stays out");
    CHECK(plug->rev_on, "the reverb too");
    printf("state ok (amp %s, master %.2f)\n", amp_voice_name(plug->amp_cur), plug->amp_set[cur][1]);
    teardown();
}

static void test_pair_slots(void)
{
    /* since the amp and the reverb joined the cycle, a pair with one of them
       was refused in silence and POSER 2 blinked for ever */
    setup(48000); assign_all(1);
    ctl[P_SELECT] = 2; run_ms(300, 0, 0); ctl[P_SELECT] = 4; run_ms(300, 0, 0);   /* DELAY */
    /* on DELAY a held VALIDATE is the tempo's door, so open the pair by its contact */
    ctl[P_PAIR_MODE] = 1; run_ms(400, 0, 0);
    CHECK(plug->pair_state == PAIR_PICK1, "the pair is open (state %d)", plug->pair_state);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);                                        /* POSER 1 */
    while (plug->sel != SLOT_REVERB) { press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(300, 0, 0); }
    tap(P_VALIDATE, 60); run_ms(600, 0, 0);                                        /* POSER 2 */
    CHECK(plug->pair_state == PAIR_LIVE && plug->pair_val == SLOT_REVERB, "DELAY + REVERB is a pair (state %d)", plug->pair_state);
    CHECK(!surf[D_VALIDATE].blinking, "and POSER 2 stops blinking");
    tap(P_VALIDATE, 60); run_ms(600, 0, 0);
    CHECK(plug->rev_on && !strcmp(surf[D_VALIDATE].label, "REVERB") && !strcmp(surf[D_VALIDATE].value, "ON"),
          "VALIDATE switches the reverb ('%s'/'%s')", surf[D_VALIDATE].label, surf[D_VALIDATE].value);
    run_ms(1200, 0, 0);
    CHECK(!strcmp(surf[D_ENC1].label, "DECAY"), "and the encoders follow it ('%s')", surf[D_ENC1].label);
    press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(1200, 0, 0);
    CHECK(plug->fx_on[FX_DELAY] && !strcmp(surf[D_ENC1].label, "FEEDBACK"), "NAV switches the delay, encoders back on it ('%s')", surf[D_ENC1].label);
    teardown();

    /* the same effect twice, or the tuner, is refused out loud */
    setup(48000); assign_all(1);
    ctl[P_SELECT] = 2; run_ms(300, 0, 0); ctl[P_SELECT] = 1; run_ms(300, 0, 0);
    press(P_VALIDATE); run_ms(2200, 0, 0); release(P_VALIDATE); run_ms(400, 0, 0);
    tap(P_VALIDATE, 60); run_ms(300, 0, 0);
    long p0 = popup.count;
    tap(P_VALIDATE, 60); run_ms(700, 0, 0);
    CHECK(plug->pair_state == PAIR_PICK2 && popup.count > p0 && !strcmp(popup.body, "TAKEN"),
          "picking the same effect twice says so ('%s')", popup.body);
    printf("pair slots ok\n");
    teardown();
}

static void test_chain_ports(void)
{
    setup(48000); assign_all(1);
    /* the web switch takes DELAY out of the chain: the pedal agrees */
    tap(P_CHON_DELAY, 60); run_ms(900, 0, 0);
    CHECK(!plug->fx_live[FX_DELAY] && !slot_visible(plug, FX_DELAY), "the web switch takes it out");
    CHECK(surf[D_NAV].value[FX_DELAY] == '-', "and the state row shows it ('%s')", surf[D_NAV].value);
    /* MASQUE: still plays, the cursor skips it */
    plug->fx_shown[FX_SOLO] = false; run_ms(600, 0, 0);          /* masked, as page 2 does it */
    CHECK(plug->fx_live[FX_SOLO] && !slot_visible(plug, FX_SOLO), "masked keeps it playing but hidden");
    int seen = 0;
    for (int k = 0; k < N_SLOT; ++k) { press(P_NAV); run_ms(80, 0, 0); release(P_NAV); run_ms(250, 0, 0);
        if (plug->sel == FX_SOLO || plug->sel == FX_DELAY) seen = 1; }
    CHECK(!seen, "the cursor skips both");
    /* the amp can leave the chain too, and it then costs nothing */
    tap(P_CHON_AMP, 60); run_ms(600, 0, 0);
    CHECK(!plug->amp_live, "the amp can be taken out");
    /* the pedal writes the same port back, so the web follows */
    ctl[P_SELECT] = 2; run_ms(300, 0, 0); ctl[P_SELECT] = 10; run_ms(900, 0, 0);   /* the tuner */
    while (plug->cfg_fx != FX_DELAY) { ctl[P_ENC4] += 0.01f; run_ms(200, 0, 0); }
    ctl[P_ENC6] += 0.01f; run_ms(900, 0, 0);
    CHECK(plug->fx_live[FX_DELAY], "put back from the pedal");
    printf("chain ports ok\n");
    teardown();
}

static void test_amp_pick_nav(void)
{
    setup(48000); assign_all(1);
    ctl[P_SELECT] = 8; run_ms(900, 0, 0);
    press(P_VALIDATE); run_ms(1000, 0, 0); release(P_VALIDATE); run_ms(500, 0, 0);
    CHECK(plug->amp_pick, "picking an amp");
    run_ms(600, 0, 0);
    CHECK(!strcmp(surf[D_NAV].label, "OK"), "NAV says what it does ('%s')", surf[D_NAV].label);
    tap(P_VALIDATE, 60); run_ms(400, 0, 0);
    const int chosen = plug->amp_cur;
    tap(P_NAV, 60); run_ms(600, 0, 0);
    CHECK(!plug->amp_pick && plug->sel == SLOT_AMP && plug->amp_cur == chosen,
          "NAV validates and stays on the amp (pick %d sel %d)", plug->amp_pick, plug->sel);
    printf("amp pick nav ok\n");
    teardown();
}

static void test_chain_paths(void)
{
    /* NAV was right; three other paths ignored the chain */
    setup(48000); assign_all(1);
    plug->fx_shown[FX_FUZZ] = false; tap(P_CHON_TREM, 60); run_ms(600, 0, 0);
    ctl[P_SELECT] = 2; run_ms(400, 0, 0);
    CHECK(plug->sel != FX_FUZZ, "SELECT skips a hidden effect (landed on %s)", slot_name(plug->sel));
    ctl[P_SELECT] = 6; run_ms(400, 0, 0);
    CHECK(plug->sel != FX_TREM, "and a removed one (landed on %s)", slot_name(plug->sel));
    ctl[P_SELECT] = 1; run_ms(400, 0, 0);
    press(P_FUZZ_ON); run_ms(700, 0, 0); release(P_FUZZ_ON); run_ms(300, 0, 0);
    CHECK(plug->sel == FX_DRIVE, "a held switch does not bring a hidden effect back (sel %s)", slot_name(plug->sel));
    CHECK(plug->fx_on[FX_FUZZ], "but a hidden effect still plays from its own switch");
    tap(P_TREM_ON, 60); run_ms(300, 0, 0);
    CHECK(!plug->fx_on[FX_TREM], "and a removed effect does not answer at all");
    printf("chain paths ok\n");
    teardown();
}

static void test_hello(void)
{
    setup(48000); plug->hello_done = false; assign_all(1);
    long p0 = popup.count;
    run_ms(3000, 0, 0);
    (void)p0; CHECK(!strcmp(popup.body, "BUILD 57"), "the binary says which build it is ('%s')", popup.body);
    printf("hello ok\n");
    teardown();
}

static void test_soft_twins(void)
{
    /* each electric amp is followed by its softer twin, at the foot */
    setup(48000); assign_all(1);
    ctl[P_SELECT] = 8; run_ms(900, 0, 0);
    press(P_VALIDATE); run_ms(1000, 0, 0); release(P_VALIDATE); run_ms(500, 0, 0);
    CHECK(plug->amp_cur == AMP_FENDER, "starting on FENDER");
    tap(P_VALIDATE, 60); run_ms(400, 0, 0);
    CHECK(plug->amp_cur == AMP_FENDER_S, "the next one is its softer twin (%s)", amp_voice_name(plug->amp_cur));
    tap(P_VALIDATE, 60); run_ms(400, 0, 0);
    CHECK(plug->amp_cur == AMP_MARSHALL, "then MARSHALL (%s)", amp_voice_name(plug->amp_cur));
    teardown();
    printf("soft twins ok\n");
}

static void test_tolerant_state(void)
{
    /* an image saved by an older build, with fewer amps and fewer ports, is
       read for what it holds instead of being thrown away */
    setup(48000); assign_all(1);
    const uint32_t np = 91, namp = 18, nset = AMP_SET_N;
    const size_t head = 5 * sizeof(uint32_t) + 7 * sizeof(int32_t) + 3 * N_FX * sizeof(int32_t);
    static unsigned char old[65536]; memset(old, 0, sizeof old);
    uint32_t *hd = (uint32_t *)old; hd[0] = 3; hd[1] = np; hd[2] = N_FX; hd[3] = namp; hd[4] = nset;
    int32_t *in = (int32_t *)(old + 5 * sizeof(uint32_t));
    in[0] = AMP_MARSHALL; in[1] = 1; in[2] = 0; in[3] = 1; in[4] = 1; in[5] = 1; in[6] = 1;
    for (int i = 0; i < N_FX; ++i) { in[7 + i] = 0; in[7 + N_FX + i] = 1; in[7 + 2 * N_FX + i] = 1; }
    float *as = (float *)(old + head);
    for (uint32_t a = 0; a < namp; ++a) for (uint32_t k = 0; k < nset; ++k) as[a * nset + k] = 0.5f;
    as[AMP_MARSHALL * nset + 1] = 0.33f;                                  /* its master */
    st_blen = head + namp * nset * sizeof(float) + np * sizeof(float);
    memcpy(st_blob, old, st_blen); st_btype = 0;
    const LV2_State_Interface *si = (const LV2_State_Interface *)descriptor.extension_data(LV2_STATE__interface);
    CHECK(si->restore(plug, st_retrieve, NULL, 0, NULL) == LV2_STATE_SUCCESS, "an older image is accepted");
    run_ms(600, 0, 0);
    CHECK(plug->amp_cur == AMP_MARSHALL && fabsf(plug->amp_set[AMP_MARSHALL][1] - 0.33f) < 0.001f,
          "and its amp comes back with its own master (%.2f)", plug->amp_set[AMP_MARSHALL][1]);
    CHECK(fabsf(plug->amp_set[AMP_FENDER_S][0] - AMP_SET_DEFAULT[AMP_FENDER_S][0]) < 0.001f,
          "an amp it did not know starts from its defaults");
    teardown();
    printf("tolerant state ok\n");
}

static void test_gates_db(void)
{
    /* a gate is a threshold in dB, OFF at the bottom of its travel */
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    sig_hz = 220.0f;
    ctl[P_FUZZ_ON] = 1; run_ms(50, 0, 0); ctl[P_FUZZ_ON] = 0; run_ms(300, 0, 0);
    ctl[P_SELECT] = 2; run_ms(900, 0, 0);
    while (strcmp(surf[D_ENC4].label, "GATE")) { ctl[P_ENC4] += 0.01f; run_ms(250, 0, 0); }
    run_ms(900, 0, 0);                                  /* let the screen catch up */
    CHECK(!strcmp(surf[D_ENC5].value, "OFF"), "the fuzz gate reads OFF at -80 ('%s')", surf[D_ENC5].value);
    ctl[P_FUZZ_GATE_DB] = -45.0f; run_ms(900, 0, 0);
    CHECK(!strcmp(surf[D_ENC5].value, "-45") && !strcmp(surf[D_ENC5].unit, "DB"),
          "and its threshold in dB once set ('%s' '%s')", surf[D_ENC5].value, surf[D_ENC5].unit);
    set_fx(plug, FX_DELAY, false); run_ms(1500, 0, 0); /* no repeats ringing on, only the fuzz */
    sig_amp = 0.2f; float play; run_ms(500, &play, 0);
    sig_amp = 0.0008f; run_ms(1500, 0, 0); float hiss; run_ms(400, &hiss, 0);
    CHECK(20 * log10f((hiss + 1e-9f) / play) < -40.0f, "at -45 dB it shuts the hiss (%.0f dB)", 20 * log10f((hiss + 1e-9f) / play));
    sig_amp = 0.1f;
    printf("gates db ok\n");
    teardown();
}

static void test_zipper(void)
{
    setup(48000); assign_all(1); ctl[P_XFADE] = 0;
    sig_hz = 220.0f; sig_amp = 0.1f;          /* do not inherit another test's signal */
    ctl[P_DRIVE_ON] = 1; run_ms(50, 0, 0); ctl[P_DRIVE_ON] = 0; run_ms(500, 0, 0);
    float base; run_ms(300, 0, &base);
    ctl[P_DRIVE_LEVEL] = 12;               /* +12 dB step on the knob */
    float md; run_ms(300, 0, &md);
    CHECK(md < base * 1.6f + 1e-4f, "level jump should not click: delta %.4f vs baseline %.4f", md, base);
    printf("zipper ok (delta %.4f vs %.4f)\n", md, base);
    teardown();
}

static void test_crossfade(void)
{
    setup(48000); assign_all(1);
    run_ms(300, 0, 0);
    float md;
    ctl[P_XFADE] = 500;
    tap(P_FUZZ_ON, 30);
    run_ms(100, 0, &md);
    /* during a 500 ms fade the wet gain must not have arrived yet */
    CHECK(plug->xf_fuzz.pos > 0.05f && plug->xf_fuzz.pos < 0.5f, "fade progress %f at 130 ms", plug->xf_fuzz.pos);
    run_ms(500, 0, &md);
    CHECK(plug->xf_fuzz.pos >= 1.0f, "fade should be complete, pos=%f", plug->xf_fuzz.pos);
    float pk_on; run_ms(200, &pk_on, 0);
    CHECK(pk_on > 0.01f, "fuzz output too quiet %f", pk_on);
    /* instant switching when xfade = 0 */
    ctl[P_XFADE] = 0; tap(P_FUZZ_ON, 30); run_ms(10, 0, 0);
    CHECK(plug->xf_fuzz.pos <= 0.0f, "xfade 0 must be instant, pos=%f", plug->xf_fuzz.pos);
    printf("crossfade ok (fuzz peak %.3f, max delta %.3f)\n", pk_on, md);
    teardown();
}

static void test_delay_tail(void)
{
    /* natural decay */
    setup(48000); assign_all(1);
    ctl[P_DL_TIME] = 200; ctl[P_DL_FB] = 0.5f; ctl[P_DL_MIX] = 0.8f; ctl[P_DL_TAIL] = 0;
    tap(P_DELAY_ON, 30); run_ms(1000, 0, 0);
    tap(P_DELAY_ON, 30);                     /* off */
    silent = 1;
    float pk1, pk2, pk3;
    run_ms(250, &pk1, 0);                    /* first repeat after switch-off */
    run_ms(250, &pk2, 0);
    run_ms(1000, 0, 0);
    run_ms(250, &pk3, 0);
    CHECK(pk1 > 0.01f, "repeats must go on after switch-off (natural), pk=%f", pk1);
    CHECK(pk2 < pk1, "repeats must decay: %f then %f", pk1, pk2);
    CHECK(pk3 < 0.002f, "repeats should have died by 1.75 s: %f", pk3);
    silent = 0;
    teardown();
    /* forced tail 300 ms */
    setup(48000); assign_all(1);
    ctl[P_DL_TIME] = 200; ctl[P_DL_FB] = 0.9f; ctl[P_DL_MIX] = 0.8f; ctl[P_DL_TAIL] = 300;
    tap(P_DELAY_ON, 30); run_ms(1000, 0, 0);
    tap(P_DELAY_ON, 30);
    silent = 1;
    run_ms(150, &pk1, 0);
    run_ms(200, 0, 0);
    run_ms(300, &pk2, 0);
    CHECK(pk1 > 0.01f, "wet still audible at 150 ms of a 300 ms tail: %f", pk1);
    CHECK(pk2 < 1e-4f, "wet must be gone after the 300 ms tail: %f", pk2);
    silent = 0;
    printf("delay tail ok (natural %.3f -> %.3f -> %.4f)\n", pk1, pk2, pk3);
    teardown();
}

static void test_screen_budget(void)
{
    setup(48000); assign_all(1);
    run_ms(1000, 0, 0);
    long before = total_msgs;
    run_ms(10000, 0, 0);
    double rate = (total_msgs - before) / 10.0;
    CHECK(rate <= 25.0, "screen rate at rest %.1f msg/s > 25", rate);
    printf("screen at rest: %.1f msg/s\n", rate);
    /* hammering: a tap every 80 ms for 10 s */
    before = total_msgs;
    for (int i = 0; i < 125; ++i) { tap(P_NAV, 30); run_ms(49, 0, 0); tap(P_DRIVE_ON, 30); run_ms(49, 0, 0); }
    rate = (total_msgs - before) / 20.0;
    CHECK(rate <= 25.0 + SCREEN_BURST / 20.0, "screen rate while hammering %.1f msg/s > 25 (+burst)", rate);
    printf("screen while hammering: %.1f msg/s\n", rate);
    /* cache forget: labels re-sent within 3 s of a clean cache */
    strcpy(surf[D_NAV].label, "XXX");
    run_ms(7000, 0, 0);   /* 12 faces, one forgets its cache every 500 ms */
    CHECK(strcmp(surf[D_NAV].label, "XXX"), "nav label must be re-sent after a page change");
    teardown();
}

static void test_unconnected(void)
{
    plug = (Mfx *)instantiate(&descriptor, 48000, "", feats);
    activate(plug);
    for (int i = 0; i < 20; ++i) run(plug, 256);      /* out not connected: must not write */
    connect_port(plug, P_IN, inbuf); connect_port(plug, P_OUT, outbuf);
    for (int i = 0; i < 20; ++i) run(plug, 256);      /* controls still on dummies */
    for (int i = 0; i < 256; ++i) CHECK(isfinite(outbuf[i]), "nan with dummy controls");
    cleanup(plug);
    printf("unconnected ports ok\n");
}

static uint32_t rng = 12345;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.0f; }

static void test_random(double rate)
{
    caps_declared = (int)(frand() * 2);
    setup(rate); assign_all((int)(frand() * 2));
    long steps = 0;
    for (int it = 0; it < 4000; ++it) {
        uint32_t blk = 1 + (uint32_t)(frand() * (MAXBLK - 1));
        int p = 2 + (int)(frand() * (N_PORTS - 2));
        float r = frand();
        switch (p) {
        case P_NAV: case P_VALIDATE: case P_DRIVE_ON: case P_FUZZ_ON: case P_CHORUS_ON: case P_DELAY_ON: case P_SOLO_ON: case P_TREM_ON:
            ctl[p] = r > 0.5f; break;
        case P_TREM_DIV: ctl[p] = 1 + (int)(r * 3); break;
        case P_DL_DIV: ctl[p] = (int)(r * 5); break;
        case P_DL_TONE: ctl[p] = 800 + r * 11200; break;
        case P_ENC4: case P_ENC5: case P_ENC6: ctl[p] = r; break;
        case P_RV_DECAY: case P_RV_DAMPING: case P_RV_MIX: case P_RV_TONE: case P_RV_SHIMMER:
        case P_AMP_MASTER: case P_AMP_BRIGHT: case P_AMP_GATE:
        case P_DL_WOW: case P_AMP_GAIN: case P_AMP_MID: case P_AMP_BASS:
        case P_AMP_TREBLE: case P_AMP_PRESENCE: ctl[p] = r; break;
        case P_AMP_ON: ctl[p] = r > 0.5f; break;
        case P_RV_ON: case P_RV_MENU: ctl[p] = 0; break;
        case P_RV_LEVEL: ctl[p] = -24 + r * 36; break;
        case P_DRIVE_GATE_DB: case P_FUZZ_GATE_DB: case P_AMP_GATE_DB: ctl[p] = -80 + r * 60; break;
        case P_CH_DRIVE: case P_CH_FUZZ: case P_CH_CHORUS: case P_CH_DELAY: case P_CH_SOLO:
        case P_CH_TREM: case P_CH_OCT: case P_CH_AMP: case P_CH_REV: ctl[p] = 0; break;
        case P_CHON_DRIVE: case P_CHON_FUZZ: case P_CHON_CHORUS: case P_CHON_DELAY: case P_CHON_SOLO:
        case P_CHON_TREM: case P_CHON_OCT: case P_CHON_AMP: case P_CHON_REV: ctl[p] = 0; break;   /* the reverb has its own test */
        case P_RV_RATIO: ctl[p] = 0.5f + r * 1.5f; break;
        case P_AMP_LEVEL: ctl[p] = -24 + r * 36; break;
        case P_AMP_VOICE: ctl[p] = (int)(r * 33); break;
        case P_AMP_CAB: ctl[p] = (int)(r * 5); break;
        case P_PAIR_MODE: case P_OCT_ON: ctl[p] = r > 0.5f; break;
        case P_OCT_MIX: ctl[p] = r; break;
        case P_OCT_TONE: ctl[p] = 300 + r * 5700; break;
        case P_OCT_SPLIT: ctl[p] = 100 + r * 1100; break;
        case P_OCT_MENU: ctl[p] = (int)(r * 5); break;
        case P_TUNER_REF: ctl[p] = 415 + r * 51; break;
        case P_DRIVE_MENU: case P_FUZZ_MENU: case P_CHORUS_MENU:
        case P_DELAY_MENU: case P_SOLO_MENU: case P_TREM_MENU: ctl[p] = (int)(r * 6); break;
        case P_ENC1: case P_ENC2: case P_ENC3: ctl[p] = r; break;
        case P_SOLO_BODY: case P_SOLO_LEVEL: ctl[p] = r * 12; break;
        case P_SELECT: ctl[p] = 1 + (int)(r * 10); break;
        case P_XFADE: ctl[p] = r * 2000; break;
        case P_HOLD: ctl[p] = 500 + r * 3500; break;
        case P_DRIVE_TONE: case P_FUZZ_TONE: ctl[p] = 1500 + r * 6500; break;
        case P_DRIVE_LEVEL: case P_FUZZ_LEVEL: ctl[p] = -24 + r * 36; break;
        case P_DRIVE_TYPE: ctl[p] = r > 0.5f; break;
        case P_CH_RATE: ctl[p] = 0.05f + r * 8; break;
        case P_DL_TIME: ctl[p] = 20 + r * 1980; break;
        case P_DL_FB: ctl[p] = r * 0.95f; break;
        case P_DL_TAIL: ctl[p] = r * 5000; break;
        case P_GATE: ctl[p] = -90 + r * 60; break;
        default: ctl[p] = r; break;
        }
        for (uint32_t i = 0; i < blk; ++i) inbuf[i] = (frand() - 0.5f) * 0.6f;
        run(plug, blk);
        int bad = 0;
        for (uint32_t i = 0; i < blk; ++i) if (!(isfinite(outbuf[i]) && fabsf(outbuf[i]) < 20.0f)) bad = 1;
        if (bad) {
            fail++;
            printf("stages in %g gate %g fuzz %g drive %g solo %g chorus %g trem %g out %g\n", dbg_stage[0], dbg_stage[1], dbg_stage[2], dbg_stage[3], dbg_stage[4], dbg_stage[5], dbg_stage[6], dbg_stage[7]);
            printf("FAIL random at it %d (port %d, blk %u): sel %d gate %.1f open %d env %g ggain %g | fuzz %.2f/%.0f/%.1f drive %.2f/%.0f/%.1f | solo %.2f %.1f %.1f cmp %g | ch %.2f %.2f %.2f | dl %.2f %.2f %.0f t%.0f | trem %.2f %.2f %.0f\n",
                   it, p, blk, plug->sel, ctl[P_GATE], plug->gate_open, plug->env, plug->gate_gain.cur,
                   plug->pval[P_FUZZ], plug->pval[P_FUZZ_TONE], plug->pval[P_FUZZ_LEVEL], plug->pval[P_DRIVE], plug->pval[P_DRIVE_TONE], plug->pval[P_DRIVE_LEVEL],
                   plug->pval[P_SOLO_SUSTAIN], plug->pval[P_SOLO_BODY], plug->pval[P_SOLO_LEVEL], plug->cmp_env,
                   plug->pval[P_CH_RATE], plug->pval[P_CH_DEPTH], plug->pval[P_CH_MIX],
                   plug->pval[P_DL_FB], plug->pval[P_DL_MIX], plug->pval[P_DL_TAIL], plug->dl_time_target_ms,
                   plug->pval[P_TREM_DEPTH], plug->pval[P_TREM_SHAPE], plug->pval[P_TREM_DIV]);
            break;
        }
        steps += blk;
    }
    printf("random session at %.0f Hz ok (%ld samples, %ld screen msgs)\n", rate, steps, total_msgs);
    teardown();
}

int main(void)
{
    caps_declared = 1;          /* first the declared-caps world */
    test_passthrough();
    test_nav_gestures();
    test_validate();
    test_tap_delay();
    test_sources();
    test_caps_zero();
    test_solo();
    test_tremolo();
    test_levels();
    test_encoders();
    test_menus();
    test_subdivision();
    test_writeback();
    test_pair();
    test_tuner();
    test_hold_announce();
    test_announce();
    test_fx_switch_hold();
    test_bars_and_doors();
    test_octave();
    test_amp();
    test_cpu_meter();
    test_chain_setup();
    test_amp_gate();
    test_reverb();
    test_state();
    test_pair_slots();
    test_chain_ports();
    test_amp_pick_nav();
    test_chain_paths();
    test_hello();
    test_soft_twins();
    test_tolerant_state();
    test_gates_db();
    test_ceiling_and_sag();
    test_zipper();
    test_crossfade();
    test_delay_tail();
    test_screen_budget();
    test_unconnected();
    caps_declared = 0;          /* then everything again as his machine does it */
    test_passthrough(); test_nav_gestures(); test_validate(); test_tap_delay(); test_solo();
    test_random(44100); test_random(48000); test_random(96000);
    printf(fail ? "\n%d FAILURE(S)\n" : "\nALL OK\n", fail);
    return fail ? 1 : 0;
}

/* Bench of the DRAWN SCREEN of MFX (BUILD48): a simulated host gives ahw:WidgetDraw,
   shows and hides the widget, and keeps the device picture. Harness copied from bench.c. */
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
/* the host's drawing feature: it keeps ITS OWN picture, changed only by
   draw_bitmap(), so what is checked is what the Dwarf would show */
static uint8_t devimg[MS_H][MS_W];
static long draws, draw_bytes, oob, dead;
static ALABS_HMI_Widget live = NULL;
static void hd_draw(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y,
                    uint16_t wd, uint16_t ht, const uint8_t *bits)
{
    int stride = (wd + 7) / 8;
    (void)h;
    if (w != live || !w) dead++;
    if (x + wd > MS_W || y + ht > MS_H) oob++;
    draws++;
    draw_bytes += bits ? stride * ht : 0;
    for (int r = 0; r < ht; r++)
        for (int c = 0; c < wd; c++) {
            int X = x + c, Y = y + r;
            if (X >= MS_W || Y >= MS_H) continue;
            devimg[Y][X] = bits ? (uint8_t)((bits[r * stride + c / 8] >> (7 - (c & 7))) & 1) : 0;
        }
}
static ALABS_HMI_WidgetDraw wdraw = { sizeof(ALABS_HMI_WidgetDraw), NULL, hd_draw };
static LV2_Feature wd_feat = { ALABS_HMI__WidgetDraw, &wdraw };
static const LV2_Feature *feats[] = { &hmi_feat, &req_feat, &map_feat, &wd_feat, NULL };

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

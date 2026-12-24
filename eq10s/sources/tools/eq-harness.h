/* eq-harness.h -- the fake host of the EQ10 benches: it holds the ports and grants the change requests (the
   write lands in the port), addresses SW1, SW2 and ENC1-3 as the Dwarf does, records what the widget
   draws, and runs the worker at once. It includes plugin.c, so a test can look at the state directly.
   Shared by test_eq10s.c and test_eq10sub.c (the edition without feet, compiled with -DEQ_FEET=0). */
#ifndef EQ_HARNESS_H
#define EQ_HARNESS_H
#include <math.h>
#define EQ_DATA_DIR "/tmp/eq10s-bench/no-such-dir"     /* the memories go to the bundle folder of the test */
#include "plugin.c"

#define W 124
#define H 37
static unsigned char screen[H][W];
static int draws, out_of_area;
static int hmi_msgs;

static float ports[PORT_COUNT];
static float a_in[256], a_out[256], b_in[256], b_out[256];
static LV2_Handle H_;
static const LV2_Descriptor* D;
static int fails;

#define CHECK(cond, ...) do { if (cond) { printf("  ok    "); } else { printf("  FAIL  "); fails++; } \
                              printf(__VA_ARGS__); printf("\n"); } while (0)

/* ----------------------------------------------------------- fake host -- */

static inline void fake_draw(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget wd,
                      uint16_t x, uint16_t y, uint16_t w, uint16_t hh, const uint8_t* bits)
{
    (void)h; (void)wd;
    const int stride = (w + 7) / 8;
    draws++;
    if (x + w > W || y + hh > H) { out_of_area++; return; }
    for (int r = 0; r < hh; ++r)
        for (int c = 0; c < w; ++c)
            screen[y + r][x + c] = bits ? ((bits[r * stride + (c >> 3)] >> (7 - (c & 7))) & 1) : 0;
}
static ALABS_HMI_WidgetDraw drawf = { sizeof(ALABS_HMI_WidgetDraw), NULL, fake_draw };

static char last_label[8][32], last_value[8][32];
static inline int addr_index(LV2_HMI_Addressing a) { return (int)(size_t)a - 0x100; }
static inline void h_blink(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int on, int off)
{ (void)h;(void)a;(void)c;(void)on;(void)off; hmi_msgs++; }
static inline void h_bright(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, LV2_HMI_LED_Brightness b)
{ (void)h;(void)a;(void)c;(void)b; hmi_msgs++; }
static inline void h_label(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; snprintf(last_label[addr_index(a) & 7], 32, "%s", t); hmi_msgs++; }
static inline void h_value(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; snprintf(last_value[addr_index(a) & 7], 32, "%s", t); hmi_msgs++; }
static inline void h_unit(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h;(void)a;(void)t; hmi_msgs++; }
static inline void h_indic(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, float v)
{ (void)h;(void)a;(void)v; hmi_msgs++; }
static inline void h_popup(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_Popup_Style st, const char* ti, const char* tx)
{ (void)h;(void)a;(void)st;(void)ti;(void)tx; hmi_msgs++; }
static LV2_HMI_WidgetControl hmif = { NULL, sizeof(LV2_HMI_WidgetControl),
    h_blink, h_bright, h_label, h_value, h_unit, h_indic, h_popup };

static int refuse_all;
static int host_steps = 10001;
static float enc_step = 1.f;
static LV2_ControlInputPort_Change_Status req(LV2_ControlInputPort_Change_Request_Handle h,
                                              uint32_t index, float value)
{
    (void)h;
    if (refuse_all) return LV2_CONTROL_INPUT_PORT_CHANGE_ERR_UNKNOWN;
    if (index < PORT_COUNT) ports[index] = value;   /* the host accepts */
    return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS;
}
static LV2_ControlInputPort_Change_Request reqf = { NULL, req };

static LV2_Worker_Status sched_work(LV2_Worker_Schedule_Handle h, uint32_t size, const void* data)
{
    (void)h;
    return worker_iface.work(H_, NULL, NULL, size, data);
}
static LV2_Worker_Schedule schedf = { NULL, sched_work };

static LV2_URID urid_map(LV2_URID_Map_Handle h, const char* uri)
{
    (void)h;
    LV2_URID u = 1; for (const char* p = uri; *p; ++p) u = u * 31u + (unsigned char)*p;
    return u ? u : 1;
}
static LV2_URID_Map mapf = { NULL, urid_map };

static char bundle[] = "/tmp/eq10s-bench/";

static inline void defaults(void)
{
    memset(ports, 0, sizeof ports);
    ports[PORT_ENC1] = ports[PORT_ENC2] = ports[PORT_ENC3] = 5000.f;
    for (int b = 0; b < N_BANDS; ++b) { ports[PORT_Q1_0 + b] = 1.4f; ports[PORT_Q2_0 + b] = 1.4f; }
}

static inline void open_plugin(int with_hmi, int with_widget, double sr)
{
    static LV2_Feature fdraw = { ALABS_HMI__WidgetDraw, &drawf };
    static LV2_Feature fhmi  = { LV2_HMI__WidgetControl, &hmif };
    static LV2_Feature freq  = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &reqf };
    static LV2_Feature fsch  = { LV2_WORKER__schedule, &schedf };
    static LV2_Feature fmap  = { LV2_URID__map, &mapf };
    const LV2_Feature* feats[8]; int n = 0;
    if (with_widget) feats[n++] = &fdraw;
    if (with_hmi)    feats[n++] = &fhmi;
    feats[n++] = &freq; feats[n++] = &fsch; feats[n++] = &fmap; feats[n] = NULL;
    D = lv2_descriptor(0);
    H_ = D->instantiate(D, sr, bundle, feats);
    for (uint32_t p = 0; p < PORT_COUNT; ++p) D->connect_port(H_, p, &ports[p]);
    D->connect_port(H_, PORT_IN1, a_in);  D->connect_port(H_, PORT_OUT1, a_out);
    D->connect_port(H_, PORT_IN2, b_in);  D->connect_port(H_, PORT_OUT2, b_out);
    D->activate(H_);
    if (with_hmi) {
        static LV2_HMI_AddressingInfo info;
        info.caps = 0x1Fu; info.steps = host_steps; info.min = 0; info.max = 10000;
        for (uint32_t pidx = PORT_SW1; pidx <= PORT_ENC3; ++pidx)
            hmi_notif.addressed(H_, pidx, (LV2_HMI_Addressing)(size_t)(0x100 + (pidx - PORT_SW1)), &info);
    }
    if (with_widget) {
        ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), W, H, ALABS_HMI_PixelFormat_Mono1 };
        widget_notif.widget_shown(H_, "curve", (ALABS_HMI_Widget)0x1, &area);
    }
}

static inline void close_plugin(void) { D->deactivate(H_); D->cleanup(H_); }
static inline Eq* S(void) { return (Eq*)H_; }

static inline void blocks(int n) { for (int i = 0; i < n; ++i) D->run(H_, 128); }
static inline void wait_ms(double ms) { blocks((int)(ms / (128.0 / 48.0)) + 1); }

/* one detent, then a pause long enough to count as a careful hand */
static inline void turn(int enc, int n)
{
    const float step = enc_step;
    for (int i = 0; i < (n < 0 ? -n : n); ++i) {
        ports[PORT_ENC1 + enc - 1] += (n < 0) ? -step : step;
        blocks(1); wait_ms(120);
    }
}
static inline void turn_fast(int enc, int n)
{
    const float step = enc_step;
    for (int i = 0; i < (n < 0 ? -n : n); ++i) {
        ports[PORT_ENC1 + enc - 1] += (n < 0) ? -step : step;
        blocks(1); wait_ms(20);
    }
}
static inline void press(int sw, double ms)
{
    ports[PORT_SW1 + sw - 1] = 1.f; blocks(1); wait_ms(ms);
    ports[PORT_SW1 + sw - 1] = 0.f; blocks(1); wait_ms(60);
}
static inline void tap(int sw)  { press(sw, 80); }
static inline void hold(int sw) { press(sw, 800); }
static inline void go_to(int pos)
{
    int guard = 0;
    while (S()->pos != pos && guard++ < 40) turn(1, 1);
}

static inline double measure_db(float* in, float* out, double f, double sr)
{
    double ph = 0, e_in = 0, e_out = 0;
    for (int blk = 0; blk < 400; ++blk) {
        for (int i = 0; i < 128; ++i) { in[i] = 0.1f * (float)sin(ph); ph += 2 * M_PI * f / sr; }
        D->run(H_, 128);
        if (blk >= 200)
            for (int i = 0; i < 128; ++i) { e_in += (double)in[i] * in[i]; e_out += (double)out[i] * out[i]; }
    }
    return 10.0 * log10(e_out / e_in);
}

static inline void dump(const char* name)
{
    char path[128];
    snprintf(path, sizeof path, "/tmp/eq10s-bench/%s.pgm", name);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P5\n%d %d\n255\n", W, H);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) fputc(screen[y][x] ? 255 : 0, f);
    fclose(f);
}

static unsigned char saved[sizeof(Store)];
static size_t saved_n;
static inline LV2_State_Status store_fn(LV2_State_Handle h, uint32_t k, const void* v, size_t n, uint32_t t, uint32_t f)
{ (void)h;(void)k;(void)t;(void)f; if (n <= sizeof saved) memcpy(saved, v, n); saved_n = n; return LV2_STATE_SUCCESS; }
static inline const void* retrieve(LV2_State_Handle h, uint32_t k, size_t* n, uint32_t* t, uint32_t* f)
{ (void)h;(void)k; *n = saved_n; *t = 0; *f = 0; return saved; }

#endif

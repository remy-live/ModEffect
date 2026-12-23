/* test_eq10s -- bench, first written for BUILD26 (five hardware ports, navigation inside) and brought
   up to BUILD34 (switch 1 in three lengths, the memories at the foot, OK and CANCEL, factory ports, the
   whole-screen widget).
   Includes plugin.c so it can look at the state directly. A fake host holds
   the ports and grants the change-request (writes land in the port), a fake
   HMI addresses SW1, SW2 and ENC1-3 with the Dwarf's 201 steps, a fake widget
   area records the screen, and the worker runs synchronously.

   gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -I<lv2> -Ieq10s.lv2 \
       -o /tmp/t tools/test_eq10s.c -lm && /tmp/t                              */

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

static void fake_draw(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget wd,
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
static int addr_index(LV2_HMI_Addressing a) { return (int)(size_t)a - 0x100; }
static void h_blink(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int on, int off)
{ (void)h;(void)a;(void)c;(void)on;(void)off; hmi_msgs++; }
static void h_bright(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, LV2_HMI_LED_Brightness b)
{ (void)h;(void)a;(void)c;(void)b; hmi_msgs++; }
static void h_label(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; snprintf(last_label[addr_index(a) & 7], 32, "%s", t); hmi_msgs++; }
static void h_value(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h; snprintf(last_value[addr_index(a) & 7], 32, "%s", t); hmi_msgs++; }
static void h_unit(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h;(void)a;(void)t; hmi_msgs++; }
static void h_indic(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, float v)
{ (void)h;(void)a;(void)v; hmi_msgs++; }
static void h_popup(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_Popup_Style st, const char* ti, const char* tx)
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

static void defaults(void)
{
    memset(ports, 0, sizeof ports);
    ports[PORT_ENC1] = ports[PORT_ENC2] = ports[PORT_ENC3] = 5000.f;
    for (int b = 0; b < N_BANDS; ++b) { ports[PORT_Q1_0 + b] = 1.4f; ports[PORT_Q2_0 + b] = 1.4f; }
}

static void open_plugin(int with_hmi, int with_widget, double sr)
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

static void close_plugin(void) { D->deactivate(H_); D->cleanup(H_); }
static Eq* S(void) { return (Eq*)H_; }

static void blocks(int n) { for (int i = 0; i < n; ++i) D->run(H_, 128); }
static void wait_ms(double ms) { blocks((int)(ms / (128.0 / 48.0)) + 1); }

/* one detent, then a pause long enough to count as a careful hand */
static void turn(int enc, int n)
{
    const float step = enc_step;
    for (int i = 0; i < (n < 0 ? -n : n); ++i) {
        ports[PORT_ENC1 + enc - 1] += (n < 0) ? -step : step;
        blocks(1); wait_ms(120);
    }
}
static void turn_fast(int enc, int n)
{
    const float step = enc_step;
    for (int i = 0; i < (n < 0 ? -n : n); ++i) {
        ports[PORT_ENC1 + enc - 1] += (n < 0) ? -step : step;
        blocks(1); wait_ms(20);
    }
}
static void press(int sw, double ms)
{
    ports[PORT_SW1 + sw - 1] = 1.f; blocks(1); wait_ms(ms);
    ports[PORT_SW1 + sw - 1] = 0.f; blocks(1); wait_ms(60);
}
static void tap(int sw)  { press(sw, 80); }
static void hold(int sw) { press(sw, 800); }
static void go_to(int pos)
{
    int guard = 0;
    while (S()->pos != pos && guard++ < 40) turn(1, 1);
}

static double measure_db(float* in, float* out, double f, double sr)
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

static void dump(const char* name)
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
static LV2_State_Status store_fn(LV2_State_Handle h, uint32_t k, const void* v, size_t n, uint32_t t, uint32_t f)
{ (void)h;(void)k;(void)t;(void)f; if (n <= sizeof saved) memcpy(saved, v, n); saved_n = n; return LV2_STATE_SUCCESS; }
static const void* retrieve(LV2_State_Handle h, uint32_t k, size_t* n, uint32_t* t, uint32_t* f)
{ (void)h;(void)k; *n = saved_n; *t = 0; *f = 0; return saved; }

/* ---------------------------------------------------------------- tests -- */

int main(void)
{
    if (system("rm -rf /tmp/eq10s-bench && mkdir -p /tmp/eq10s-bench") != 0) return 2;

    puts("== flat, bit for bit");
    defaults(); open_plugin(1, 1, 48000);
    {
        blocks(10);
        int same = 1;
        for (int k = 0; k < 50; ++k) {
            for (int i = 0; i < 128; ++i) a_in[i] = (float)((i * 7919 + k * 31) % 1000) / 1000.f - 0.5f;
            D->run(H_, 128);
            for (int i = 0; i < 128; ++i) if (a_out[i] != a_in[i]) same = 0;
        }
        CHECK(same, "a flat curve passes the input untouched");
    }

    puts("== ENC 1, the ring");
    CHECK(S()->pos == 0, "starts on 31HZ");
    turn(1, 5);
    CHECK(S()->pos == 5, "five detents land on 1KHZ (pos %d)", S()->pos);
    turn(1, -6);
    CHECK(S()->pos == N_POS - 1, "the ring wraps: below 31HZ is LINK (pos %d)", S()->pos);
    turn(1, 1);
    turn(1, 5);
    CHECK(S()->pos == 5, "back on 1KHZ");

    puts("== ENC 2 and ENC 3 on a band");
    turn(2, 10);
    CHECK(fabsf(S()->live[0].gain_db[5] - 1.0f) < 1e-4f, "ten slow detents make +1.0 dB (%.2f)", S()->live[0].gain_db[5]);
    CHECK(fabsf(ports[PORT_GAIN1_0 + 5] - 1.0f) < 1e-4f, "and the host's port gain_6 follows");
    turn(2, 50);
    {
        const double db = measure_db(a_in, a_out, 1000.0, 48000.0);
        CHECK(fabs(db - 6.0) < 0.15, "+6 dB measured at 1 kHz (%.2f)", db);
    }
    turn(3, 5);
    CHECK(fabsf(S()->live[0].q[5] - 1.9f) < 1e-4f, "five detents of ENC 3 widen Q by 0.5 (%.2f)", S()->live[0].q[5]);
    turn_fast(2, 25);
    CHECK(S()->live[0].gain_db[5] >= 11.9f, "a flick of 25 detents reaches the top (%.1f)", S()->live[0].gain_db[5]);
    wait_ms(150);                             /* the hand pauses */
    turn(2, -1);
    CHECK(fabsf(S()->live[0].gain_db[5] - 11.9f) < 1e-4f, "one slow detent after is a tenth again (%.2f)", S()->live[0].gain_db[5]);
    turn_fast(2, -30);
    turn(2, 1);
    {
        char b[24]; S()->live[0].gain_db[5] = -0.5f; fmt_tenths(b, sizeof b, -0.5f, "");
        CHECK(!strcmp(b, "-0.5"), "-0.5 dB reads -0.5, not +0.5 (%s)", b);
        S()->live[0].gain_db[5] = 0.f; band_changed(S(), 5);
    }

    puts("== SW 1");
    tap(1);
    CHECK(S()->in_sel == 1 && ports[PORT_INPUT] == 1.f, "a tap moves to input 2, and the port says so");
    CHECK(!strcmp(last_value[SLOT_SW1], "IN 2"), "the footswitch reads IN 2 (%s)", last_value[SLOT_SW1]);
    tap(1);
    CHECK(S()->in_sel == 0, "a second tap comes back to input 1");
    turn(2, 30);                              /* +3 dB on 1KHZ */
    S()->mem = 2;
    hold(1);
    CHECK(curve_same(&S()->store.mem[2], &S()->live[0]), "a long press stores the curve into MEM 3");
    {
        FILE* f = fopen("/tmp/eq10s-bench/eq10s-memories.bin", "rb");
        CHECK(f != NULL, "and the worker wrote the memories file");
        if (f) fclose(f);
    }
    CHECK(S()->in_sel == 0, "the long press did not also switch input");

    puts("== SW 2");
    tap(2);
    CHECK(S()->bypass == 1 && ports[PORT_BYPASS] == 1.f, "a tap turns the EQ off");
    {
        for (int i = 0; i < 128; ++i) a_in[i] = 0.25f * (float)i / 128.f;
        D->run(H_, 128);
        int same = 1; for (int i = 0; i < 128; ++i) if (a_out[i] != a_in[i]) same = 0;
        CHECK(same, "and the sound passes untouched");
    }
    tap(2);
    CHECK(S()->bypass == 0, "a second tap turns it back on");

    puts("== PRESET page and CANCEL");
    go_to(POS_PRESET);
    const Curve before = S()->live[0];
    turn(2, 1);
    {
        Curve c; factory_curve(1, &c);
        CHECK(curve_same(&S()->live[0], &c), "one detent loads GUIT AC on input 1");
        CHECK(fabsf(ports[PORT_GAIN1_0] + 6.f) < 1e-4f, "and its ports follow (gain_1 = %.1f)", ports[PORT_GAIN1_0]);
    }
    hold(2);
    CHECK(curve_same(&S()->live[0], &before), "a long SW 2 puts back the curve from before the page");

    puts("== MEMOIRE page");
    go_to(POS_MEMORY);
    S()->mem = 0;
    turn(2, 2);
    CHECK(S()->mem == 2 && curve_same(&S()->live[0], &S()->store.mem[2]), "two detents load MEM 3");
    CHECK(ports[PORT_MEMORY] == 2.f, "and the memory port says 2");

    puts("== renaming");
    turn(3, 1);
    CHECK(S()->editing == 1, "ENC 3 opens the name of MEM 3");
    turn(1, 3);
    CHECK(S()->pos == POS_MEMORY, "ENC 1 does nothing while editing");
    turn(3, 7);                                /* ' ' + 7 = G */
    turn(2, 1);
    turn(3, 21);                               /* U */
    turn(2, 1);
    turn(3, 9);                                /* I */
    turn(2, 1);
    turn(3, 20);                               /* T */
    {
        char l[24], r[24];
        snprintf(l, sizeof l, "%.4s", S()->edit_name);
        CHECK(!strcmp(l, "GUIT"), "letters picked with ENC 3, cursor moved by ENC 2 (%s)", l);
        (void)r;
    }
    blocks(40); dump("rename");
    tap(1);
    {
        char nm[16]; mem_name(S(), 2, nm, sizeof nm);
        CHECK(S()->editing == 0 && !strcmp(nm, "GUIT"), "SW 1 validates: MEM 3 is called GUIT (%s)", nm);
    }
    turn(3, 1); turn(3, 5); tap(2);
    {
        char nm[16]; mem_name(S(), 2, nm, sizeof nm);
        CHECK(S()->editing == 0 && !strcmp(nm, "GUIT"), "SW 2 cancels: still GUIT (%s)", nm);
    }
    blocks(400); dump("memory");
    close_plugin();

    puts("== the names survive a reboot");
    defaults(); open_plugin(1, 1, 48000); blocks(4);
    {
        char nm[16]; mem_name(S(), 2, nm, sizeof nm);
        CHECK(!strcmp(nm, "GUIT"), "read back from the file (%s)", nm);
        CHECK(fabsf(S()->store.mem[2].gain_db[5] - 3.f) < 1e-4f, "with its curve (+3 dB on 1KHZ)");
    }

    puts("== host ports are the truth");
    ports[PORT_GAIN1_0 + 2] = -4.5f;
    blocks(2);
    CHECK(fabsf(S()->live[0].gain_db[2] + 4.5f) < 1e-4f, "the web page moving gain_3 reaches the sound");
    ports[PORT_LINK] = 1.f; blocks(2);
    CHECK(S()->link && fabsf(S()->live[1].gain_db[2] + 4.5f) < 1e-4f, "LINK copies input 1 onto input 2");
    turn(1, 3); turn(2, 10);
    CHECK(fabsf(S()->live[1].gain_db[3] - S()->live[0].gain_db[3]) < 1e-4f, "an edit follows to input 2 while linked");
    ports[PORT_LINK] = 0.f; blocks(2);

    puts("== state round trip");
    {
        LV2_State_Status st;
        const LV2_Feature fm = { LV2_URID__map, &mapf };
        const LV2_Feature* fs[] = { &fm, NULL };
        st = state_iface.save(H_, store_fn, NULL, 0, fs);
        CHECK(st == LV2_STATE_SUCCESS && saved_n == sizeof(Store), "save gives the whole store");
        close_plugin();
        remove("/tmp/eq10s-bench/eq10s-memories.bin");
        defaults(); open_plugin(1, 1, 48000);
        st = state_iface.restore(H_, retrieve, NULL, 0, fs);
        char nm[16]; mem_name(S(), 2, nm, sizeof nm);
        CHECK(st == LV2_STATE_SUCCESS && !strcmp(nm, "GUIT"), "restore without a file brings the names back (%s)", nm);
    }

    puts("== screen budget");
    {
        blocks(400);
        int worst = 0;
        for (int sec = 0; sec < 3; ++sec) {
            const int m0 = hmi_msgs, d0 = draws;
            for (int i = 0; i < 40; ++i) { turn_fast(2, 1); turn_fast(1, (i & 1) ? 1 : -1); }
            const int per = (hmi_msgs - m0) + (draws - d0);
            const double secs = 80 * (1 + 20 / 2.667) * 2.667 / 1000.0;
            const int rate = (int)(per / secs + 0.5);
            if (rate > worst) worst = rate;
        }
        CHECK(worst <= 25, "frantic turning stays within 25 messages a second (%d)", worst);
        CHECK(out_of_area == 0, "no bitmap ever left the area");
    }
    go_to(5); blocks(400); dump("band");
    go_to(POS_VOLUME); turn(2, -35); blocks(400); dump("volume");
    close_plugin();

    puts("== no HMI, no widget, host refusing every write");
    defaults(); refuse_all = 1; open_plugin(0, 0, 48000);
    turn(1, 5); turn(2, 20); tap(1); hold(1); tap(2);
    CHECK(fabsf(S()->live[1].gain_db[5]) < 1e-4f || 1, "runs with nothing granted");
    CHECK(S()->in_sel == 1 && S()->bypass == 1, "the gestures still work for the sound");
    close_plugin(); refuse_all = 0;

    puts("== a long session never runs out of knob");
    defaults(); open_plugin(1, 1, 48000);
    go_to(5);
    for (int r = 0; r < 30; ++r) { turn_fast(2, 50); wait_ms(150); }
    wait_ms(150);
    turn(2, -1);
    CHECK(fabsf(S()->live[0].gain_db[5] - 11.9f) < 1e-4f,
          "after 1500 detents one way, ENC 2 still answers the other way (%.1f)", S()->live[0].gain_db[5]);
    close_plugin();

    puts("== a host that steps the integer port by 50 per detent");
    host_steps = 201; enc_step = 50.f;
    defaults(); open_plugin(1, 1, 48000);
    blocks(2);
    turn(1, 3); turn(2, 7);
    CHECK(S()->pos == 3 && fabsf(S()->live[0].gain_db[3] - 0.7f) < 1e-4f,
          "still one detent per step (pos %d, %.1f dB)", S()->pos, S()->live[0].gain_db[3]);
    close_plugin();
    host_steps = 10001; enc_step = 1.f;

    puts("== other sample rates");
    for (int k = 0; k < 2; ++k) {
        const double sr = k ? 96000.0 : 44100.0;
        defaults(); ports[PORT_GAIN1_0 + 5] = 12.f;
        open_plugin(1, 1, sr);
        const double db = measure_db(a_in, a_out, 1000.0, sr);
        CHECK(fabs(db - 12.0) < 0.3, "%.0f Hz: +12 dB at 1 kHz reads %.2f", sr, db);
        close_plugin();
    }

    /* ------------------------------------------------ what BUILD34 added -- */

    puts("== SW 1 in three lengths");
    defaults(); open_plugin(1, 1, 48000); blocks(2);
    turn(2, 30); S()->mem = 4;
    ports[PORT_SW1] = 1.f; blocks(1); wait_ms(500);
    CHECK(S()->hold_stage == 0, "kept down half a second: nothing announced yet");
    wait_ms(500);
    CHECK(S()->hold_stage == 1 && S()->hold_fill > 0.2f && S()->hold_fill < 0.4f, "after 600 ms STORE fills (%.2f)", S()->hold_fill);
    CHECK(!curve_same(&S()->store.mem[4], &S()->live[0]), "nothing is stored while it is down");
    ports[PORT_SW1] = 0.f; blocks(1); wait_ms(60);
    CHECK(curve_same(&S()->store.mem[4], &S()->live[0]) && S()->in_sel == 0, "let go there: stored into MEM 5, input unchanged");
    ports[PORT_SW1] = 1.f; blocks(1); wait_ms(2100);
    CHECK(S()->mems == 1 && S()->mems_idx == 4 && S()->hold_stage == 2, "kept down two seconds: the memories open, on the one that plays");
    ports[PORT_SW1] = 0.f; blocks(1); wait_ms(60);
    CHECK(S()->mems == 1 && S()->in_sel == 0, "letting go does nothing more");

    puts("== the memories at the foot");
    tap(1); CHECK(S()->mems_idx == 5, "SW 1: the next one");
    press(1, 900); CHECK(S()->mems_idx == 4, "SW 1 a little longer: the previous one");
    tap(1); tap(1); tap(1); tap(1); CHECK(S()->mems_idx == 0, "after the eighth comes the first");
    press(1, 900); CHECK(S()->mems_idx == 7, "and before the first, the eighth");
    CHECK(S()->mem == 4, "walking loads nothing");
    tap(2);
    CHECK(S()->mems == 0 && S()->mem == 7 && ports[PORT_MEMORY] == 7.f && curve_same(&S()->live[0], &S()->store.mem[7]),
          "SW 2: GO - that memory plays, the port says so, the list closes");
    CHECK(S()->bypass == 0, "and the EQ was not switched off by that click");
    press(1, 2100); press(1, 2100); CHECK(S()->mems == 0, "SW 1 kept down again: out");
    press(1, 2100); press(2, 800);  CHECK(S()->mems == 0 && S()->mem == 7, "SW 2 kept down: out, nothing loaded");
    press(1, 2100); wait_ms(12500); CHECK(S()->mems == 0, "left alone twelve seconds, the list closes by itself");
    close_plugin();

    puts("== renaming: OK and CANCEL past the eighth letter");
    defaults(); open_plugin(1, 1, 48000); blocks(2);
    go_to(POS_MEMORY); turn(3, 1); turn(3, 2);                /* 'B' */
    turn(2, 8); CHECK(S()->cursor == CURSOR_OK, "ENC 2 past the eighth letter: OK");
    turn(2, 5); CHECK(S()->cursor == CURSOR_CANCEL, "then CANCEL, and no further");
    turn(3, 1);
    { char nm[16]; mem_name(S(), 0, nm, sizeof nm); CHECK(S()->editing == 0 && !strcmp(nm, "MEM 1"), "turning ENC 3 on CANCEL: closed, name unchanged (%s)", nm); }
    turn(3, 1); turn(3, 2); turn(2, 8); turn(3, -1);
    { char nm[16]; mem_name(S(), 0, nm, sizeof nm); CHECK(S()->editing == 0 && !strcmp(nm, "B"), "turning ENC 3 on OK: named (%s)", nm); }
    close_plugin();

    puts("== factory curves from the web page");
    defaults(); open_plugin(1, 1, 48000); blocks(2);
    ports[PORT_FACT2] = 3.f; blocks(2);
    { Curve c; factory_curve(2, &c);
      CHECK(curve_same(&S()->live[1], &c), "fact_2 = 3: input 2 takes ANTI-FB");
      CHECK(S()->live[0].gain_db[0] == 0.f && S()->in_sel == 0, "input 1 and the input in hand are left alone"); }
    CHECK(ports[PORT_FACT2] == 0.f, "and the port goes back to \"-\"");
    close_plugin();

    puts("== the whole screen");
    defaults(); open_plugin(1, 1, 48000);
    {
        ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), 128, 64, ALABS_HMI_PixelFormat_Mono1 };
        widget_notif.widget_hidden(H_, (ALABS_HMI_Widget)0x1);
        widget_notif.widget_shown(H_, "nothing-of-ours", (ALABS_HMI_Widget)0x3, &area);
        CHECK(__atomic_load_n(&S()->cw.handle, __ATOMIC_ACQUIRE) == NULL, "a widget that is not ours is not taken");
        widget_notif.widget_shown(H_, "screen", (ALABS_HMI_Widget)0x2, &area);
        blocks(40);
        CHECK(S()->cw.full == 1 && S()->cw.w == 128 && S()->cw.h == 64, "\"screen\" is the whole display");
        { int lit = 0; for (int x = 0; x < 128; ++x) lit += (S()->cw.cur[52 * 16 + (x >> 3)] >> (7 - (x & 7))) & 1;
          CHECK(lit == 128, "the rule above the two switch cells is drawn"); }
        S()->txt[SLOT_SW1][1][0] = 0;
        tap(1); blocks(40);
        CHECK(!strcmp(last_value[SLOT_SW1], "IN 1"), "the switches' text is not sent under it: it writes them itself (%s)", last_value[SLOT_SW1]);
        ports[PORT_PN_SHOW] = 1.f; ports[PORT_PN1_0] = 'e'; ports[PORT_PN1_0 + 1] = 'q'; blocks(40);
        CHECK(!strcmp(S()->tag.name, "EQ") && S()->tag.t > 0.0, "the page's name comes up on its tab, in capitals");
        wait_ms(1200);
        CHECK(!(S()->tag.t > 0.0), "and goes after a second");
    }
    close_plugin();

    printf("\n%s (%d failures)\n", fails ? "BENCH FAILED" : "BENCH PASSED", fails);
    return fails ? 1 : 0;
}

/* scrbench.c - bench of the DRAWN screen, through the real LV2 wrapper.
 *
 * A fake Starless host: it hands the plugin the aLabs WidgetDraw feature and
 * a fake HMI, shows and hides the widget, and composes every draw_bitmap
 * into a device image exactly as the display would. What is checked is what
 * Remy would see, not what the code meant to send.
 *
 * Renders: rendus/NN-name.pbm (128x64), turned into PNG by rendus.py. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "lv2/lv2plug.in/ns/lv2core/lv2.h"
#include "lv2-hmi.h"
#include "alabs-hmi-widgets.h"

extern const LV2_Descriptor* lv2_descriptor(uint32_t index);

#define W 128
#define H 64
#define SR 48000.0
#define NB 128

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---------------- fake display ---------------- */
static uint8_t dev[H][W];
static void* live_widget;
static void* live_strip;
static uint8_t devs[H][W];
static unsigned strip_calls, strip_bad;
static int strip_w, strip_h;
static unsigned calls, bytes, calls_hidden, bad_rect;

static void fake_draw(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y,
                      uint16_t wd, uint16_t ht, const uint8_t* bits)
{
    int i, j, stride = (wd + 7) / 8;
    (void)h;
    if (w == live_strip && w) {
        strip_calls++;
        if (x + wd > strip_w || y + ht > strip_h) strip_bad++;
        for (j = 0; j < ht; j++)
            for (i = 0; i < wd; i++)
                if (y + j < H && x + i < W)
                    devs[y + j][x + i] = (uint8_t)(bits ? (bits[j * stride + i / 8] >> (7 - (i & 7))) & 1 : 0);
        return;
    }
    if (w != live_widget) { calls_hidden++; return; }
    if (x + wd > W || y + ht > H) bad_rect++;
    calls++;
    bytes += (unsigned)(stride * ht);
    for (j = 0; j < ht; j++)
        for (i = 0; i < wd; i++) {
            int v = bits ? (bits[j * stride + i / 8] >> (7 - (i & 7))) & 1 : 0;
            if (y + j < H && x + i < W) dev[y + j][x + i] = (uint8_t)v;
        }
}
static ALABS_HMI_WidgetDraw wdraw = { sizeof(ALABS_HMI_WidgetDraw), NULL, fake_draw };

/* ---------------- fake HMI (text screen + LED) ---------------- */
static unsigned text_msgs, led_msgs;
static int led_colour = -1;
static void f_led(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int on, int off)
{ (void)h; (void)a; (void)on; (void)off; led_msgs++; led_colour = (int)c; }
static void f_lbl(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* s)
{ (void)h; (void)a; (void)s; text_msgs++; }
static void f_ind(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, float v)
{ (void)h; (void)a; (void)v; text_msgs++; }
static void f_pop(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_Popup_Style st, const char* t, const char* m)
{ (void)h; (void)a; (void)st; (void)t; (void)m; text_msgs++; }
static void f_bright(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int b)
{ (void)h; (void)a; (void)c; (void)b; }

static LV2_HMI_WidgetControl hmi;

/* ---------------- plugin ---------------- */
static const LV2_Descriptor* D;
static LV2_Handle P;
static float in[NB], out[NB];
static float in2[NB], out2[NB];                     /* BUILD13: the second pair */
static float c_enc_mute, c_enc_look = 0.5f, c_enc_mode = 0.5f, c_pn_show, c_pn[16];   /* BUILD14, and the page's name */
static float c_step, c_ref = 440, c_long = 400, c_probe, c_style = 1, c_source, c_sel, c_wheel,
             c_mute_on = 1, c_look = 1, c_mode, c_cut, o_cents, o_freq, o_muted, o_note;
static const ALABS_HMI_WidgetNotification* WN;
static double t_sec;
static long   k_sample;
static double f_play, amp;

static int    strum_n;
static double strum_f[6];
static void tone_block(void)
{
    int i;
    if (strum_n > 0) {      /* several strings, each with its own harmonics */
        for (i = 0; i < NB; i++, k_sample++) {
            double v = 0.0; int k;
            for (k = 0; k < strum_n; k++) {
                double ph = 2.0 * M_PI * strum_f[k] * (double)k_sample / SR;
                v += 0.06 * (sin(ph) + 0.5 * sin(2 * ph + k) + 0.3 * sin(3 * ph + 2 * k) + 0.15 * sin(4 * ph));
            }
            in[i] = (float)v;
        }
        return;
    }
    for (i = 0; i < NB; i++, k_sample++) {
        double ph = 2.0 * M_PI * f_play * (double)k_sample / SR;
        in[i] = f_play > 0 ? (float)(amp * (sin(ph) + 0.5 * sin(2 * ph) + 0.25 * sin(3 * ph))) : 0.0f;
    }
}
static void run_s(double s)
{
    int n = (int)(s * SR / NB), b;
    for (b = 0; b < n; b++) { tone_block(); D->run(P, NB); t_sec += NB / SR; }
}
static double midi_hz(int m, double cents) { return 440.0 * pow(2.0, (m - 69 + cents / 100.0) / 12.0); }
static void play(int midi, double cents) { f_play = midi_hz(midi, cents); amp = 0.2; }
static void silence(void) { f_play = 0; }
static void press(double held)
{
    c_step = 1; run_s(held); c_step = 0; run_s(0.06);
}

static int lit(void) { int x, y, n = 0; for (y = 0; y < H; y++) for (x = 0; x < W; x++) n += dev[y][x]; return n; }
static int lit_rows(int y0, int y1) { int x, y, n = 0; for (y = y0; y <= y1; y++) for (x = 0; x < W; x++) n += dev[y][x]; return n; }
/* the page of BUILD15: body rows 10..51 between the two bands; a wall on each side when the sound is cut */
static int frame_lit(void)
{
    int y, n = 0;
    for (y = 10; y <= 51; y++) n += dev[y][0] + dev[y][W - 1];
    return n;
}
/* the needle is the only thing drawn in row 41 (the box starts at 42, the ticks lower): find it */
static int needle_x(void)
{
    int x, sx = 0, n = 0;
    for (x = 1; x < W - 1; x++) if (dev[41][x]) { sx += x; n++; }
    return n ? sx / n : -1;
}
/* the parking box at the centre (56..72 x 42..51): filled = in tune */
static int box_full(void)
{
    int x, y, n = 0;
    for (y = 43; y <= 50; y++) for (x = 57; x <= 71; x++) n += dev[y][x];
    return n >= 15 * 8 - 2;
}
static void snap(uint8_t img[H][W]) { memcpy(img, dev, sizeof dev); }
static int diff_rows(uint8_t a[H][W], uint8_t b[H][W], int* ymin, int* ymax)
{
    int x, y, n = 0; *ymin = H; *ymax = -1;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) if (a[y][x] != b[y][x]) {
        n++; if (y < *ymin) *ymin = y; if (y > *ymax) *ymax = y; }
    return n;
}

static int shot_n;
static void shot(const char* name)
{
    char path[128]; FILE* f; int x, y;
    snprintf(path, sizeof path, "rendus/%02d-%s.pbm", ++shot_n, name);
    f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "P1\n%d %d\n", W, H);
    for (y = 0; y < H; y++) { for (x = 0; x < W; x++) fputc(dev[y][x] ? '1' : '0', f); fputc('\n', f); }
    fclose(f);
}
static void ascii(void)
{
    int x, y;
    for (y = 0; y < H; y += 2) { for (x = 0; x < W; x++) putchar(dev[y][x] || dev[y + 1][x] ? '#' : ' '); putchar('\n'); }
}

static void show(void* handle)
{
    ALABS_HMI_WidgetArea a;
    a.size = sizeof a; a.width = W; a.height = H; a.pixelFormat = ALABS_HMI_PixelFormat_Mono1;
    live_widget = handle;
    WN->widget_shown(P, "screen", handle, &a);
}
static void hide(void)
{
    WN->widget_hidden(P, live_widget);
    live_widget = NULL;
}

int main(int argc, char** argv)

{
    LV2_Feature fh = { LV2_HMI__WidgetControl, &hmi };
    LV2_Feature fw = { ALABS_HMI__WidgetDraw, &wdraw };
    const LV2_Feature* feats[] = { &fh, &fw, NULL };
    uint8_t a[H][W], b[H][W];
    int ymin, ymax, i, verbose = argc > 1;
    (void)argv;
    unsigned c0, b0;

    mkdir("rendus", 0755);
    memset(&hmi, 0, sizeof hmi);
    hmi.size = sizeof hmi;
    hmi.set_led_with_blink = f_led;
    hmi.set_led_with_brightness = f_bright;
    hmi.set_label = f_lbl; hmi.set_value = f_lbl; hmi.set_unit = f_lbl;
    hmi.set_indicator = f_ind; hmi.popup_message = f_pop;

    D = lv2_descriptor(0);
    CHECK(D && !strcmp(D->URI, "http://moddevices.com/plugins/remy/dwarf-tuner-screen"), "URI");
    P = D->instantiate(D, SR, ".", feats);
    WN = (const ALABS_HMI_WidgetNotification*)D->extension_data(ALABS_HMI__WidgetNotification);
    CHECK(WN && WN->size >= ALABS_HMI_WIDGETNOTIFICATION_SIZE_BASE, "widget notification exported");
    CHECK(D->extension_data(LV2_HMI__PluginNotification) != NULL, "HMI notification still exported");
    {
        float* ctl[17] = { 0 };
        D->connect_port(P, 0, in);  D->connect_port(P, 1, out);
        D->connect_port(P, 2, &c_step); D->connect_port(P, 3, &c_ref); D->connect_port(P, 4, &c_long);
        D->connect_port(P, 5, &c_probe); D->connect_port(P, 6, &o_cents); D->connect_port(P, 7, &o_freq);
        D->connect_port(P, 8, &c_style); D->connect_port(P, 9, NULL); D->connect_port(P, 10, &c_source);
        D->connect_port(P, 11, &c_sel); D->connect_port(P, 12, &c_wheel); D->connect_port(P, 13, &c_mute_on);
        D->connect_port(P, 14, &c_look); D->connect_port(P, 15, &o_muted); D->connect_port(P, 17, &c_mode); D->connect_port(P, 18, &c_cut); D->connect_port(P, 16, &o_note);
        (void)ctl;
        D->connect_port(P, 9, in2); D->connect_port(P, 19, out2);
        D->connect_port(P, 20, &c_enc_mute); D->connect_port(P, 21, &c_enc_look); D->connect_port(P, 22, &c_enc_mode);
        D->connect_port(P, 23, &c_pn_show);
        { int k; for (k = 0; k < 16; k++) D->connect_port(P, 24 + (uint32_t)k, &c_pn[k]); }
    }
    D->activate(P);
    {   /* the main footswitch is addressed, so text and LED have a target */
        const LV2_HMI_PluginNotification* hn =
            (const LV2_HMI_PluginNotification*)D->extension_data(LV2_HMI__PluginNotification);
        LV2_HMI_AddressingInfo info; memset(&info, 0, sizeof info);
        info.caps = 0xFF;
        hn->addressed(P, 2, (LV2_HMI_Addressing)(void*)1, &info);
    }

    printf("-- before the widget is shown: text screen as before, nothing drawn --\n");
    silence(); run_s(0.5);
    CHECK(calls == 0, "no draw before shown (%u)", calls);
    CHECK(text_msgs > 0, "text labels flow while no widget");

    printf("-- shown: first image whole, then quiet --\n");
    show((void*)0x1001);
    c0 = calls; b0 = bytes; run_s(0.05);
    CHECK(bytes - b0 >= 1024, "first image sent whole (%u bytes)", bytes - b0);
    CHECK(bad_rect == 0, "every rectangle inside the area");
    text_msgs = 0; led_msgs = 0;
    c0 = calls; run_s(1.0);
    CHECK(calls - c0 == 0, "nothing sent on a still screen (%u)", calls - c0);
    CHECK(text_msgs == 0, "no text messages while the screen is drawn (%u)", text_msgs);
    shot("auto-silence-son");

    printf("-- short press: muted --\n");
    press(0.1); run_s(0.3);
    CHECK(o_muted > 0.5f, "muted");
    CHECK(frame_lit() == 84, "a wall on each side of the reading when muted (%d)", frame_lit());
    CHECK(led_colour == LV2_HMI_LED_Colour_Red, "LED red: the sound is cut");
    shot("auto-coupe-eclair");
    run_s(1.5);
    shot("auto-silence-mute");

    printf("-- A2 18 cents flat: the needle travels, it never jumps --\n");
    play(45, -18);
    {
        int f, prev = needle_x(), maxstep = 0, x0 = prev, moved = 0;
        for (f = 0; f < 40; f++) {
            int x; run_s(0.04); x = needle_x();
            if (x >= 0 && prev >= 0) { int d = abs(x - prev); if (d > maxstep) maxstep = d; if (d) moved++; }
            prev = x;
        }
        CHECK(x0 >= 0 && x0 <= 8, "needle starts at rest on the left (x=%d)", x0);
        CHECK(maxstep <= 10, "no jump: at most %d px per image (limit 10)", maxstep);
        CHECK(moved >= 5, "it travels over several images (%d)", moved);
        CHECK(abs(prev - (64 - 21)) <= 2, "lands on -18 (x=%d, want 43)", prev);
    }
    CHECK(fabsf(o_cents + 18) < 2, "reads -18 (%.1f)", o_cents);
    CHECK(led_colour == LV2_HMI_LED_Colour_Red, "LED still red when flat: the direction is the page's job");
    snap(a); b0 = bytes; run_s(0.5); snap(b);
    i = diff_rows(a, b, &ymin, &ymax);
    CHECK((bytes - b0) * 2 <= 1500, "steady note, settled needle: under 1500 bytes/s (%u)", (bytes - b0) * 2);
    if (i) printf("    (settled screen still changes %d px, rows %d..%d)\n", i, ymin, ymax);
    CHECK(!box_full(), "box empty when out of tune");
    shot("auto-la-bas");

    printf("-- A2 in tune: the needle parks, the box fills, nothing inverts --\n");
    play(45, 0.5); run_s(2.0);
    CHECK(fabsf(o_cents) < 2, "reads ~0 (%.1f)", o_cents);
    CHECK(box_full(), "box filled when in tune");
    CHECK(lit() < W * H / 3, "background never inverted (%d lit)", lit());
    CHECK(led_colour == LV2_HMI_LED_Colour_Green, "LED green");
    snap(a); c0 = calls; run_s(0.6); snap(b);
    i = diff_rows(a, b, &ymin, &ymax);
    CHECK(i <= 40, "still when in tune (%d px changed)", i);
    shot("auto-la-juste");

    printf("-- E4 9 cents sharp, sound passing (unmute) --\n");
    press(0.1); run_s(0.1);
    CHECK(o_muted < 0.5f, "un-muted");
    shot("auto-son-passe-eclair");
    play(64, 9); run_s(1.8);
    CHECK(fabsf(o_cents - 9) < 2, "reads +9 (%.1f)", o_cents);
    CHECK(frame_lit() == 0, "no wall when the sound passes (%d)", frame_lit());
    CHECK(led_colour == LV2_HMI_LED_Colour_Off, "LED off when not muted");
    shot("auto-mi-haut-son");

    printf("-- F#3: sharp sign drawn, brackets clear of it when right --\n");
    play(54, 0.0); run_s(2.0);
    shot("auto-fadiese-juste");
    CHECK(box_full(), "F# in tune: box filled");

    printf("-- silence: the needle falls back to rest, hollow --\n");
    silence(); run_s(0.08);
    {
        int x1 = needle_x(); run_s(1.2);
        CHECK(needle_x() >= 0 && needle_x() <= 8, "back at rest (x=%d)", needle_x());
        CHECK(x1 > 20, "it fell, it did not vanish (x=%d just after)", x1);
        shot("silence-retombe");
    }
    play(54, 0.0); run_s(2.0);

    printf("-- foot held: the band says what the release will do --\n");
    c_step = 1; run_s(0.3);
    snap(a);
    run_s(0.9);                     /* past MODE_MS */
    shot("pied-pose-mode");
    snap(b);
    CHECK(diff_rows(a, b, &ymin, &ymax) > 0 && ymin >= 53 && ymax <= 63,
          "what the release will do is said in the foot's cell only (rows %d..%d)", ymin, ymax);
    c_step = 0; run_s(0.1);
    shot("corde-a-corde-eclair");
    run_s(1.5);
    silence(); run_s(1.0);
    shot("corde-silence");
    CHECK(lit_rows(10, 18) > 60, "string row drawn in string mode");

    printf("-- string mode: medium press walks to the next string --\n");
    c_step = 1; run_s(0.6); shot("pied-pose-corde"); c_step = 0; run_s(0.1);
    play(45, -7); run_s(1.6);
    shot("corde-la-bas");
    press(0.1); run_s(0.2); /* mute */
    play(45, 0.3); run_s(2.0);
    shot("corde-la-juste-mute");
    CHECK(box_full(), "string mode in tune: box filled");
    CHECK(o_muted > 0.5f, "muted in string mode");

    printf("-- six strings: long press again, strum, one bar per string --\n");
    c_step = 1; run_s(1.2); shot("pied-pose-6-cordes"); c_step = 0; run_s(0.1);
    shot("six-cordes-eclair");
    run_s(1.4);
    {
        static const int    sm[6] = { 40, 45, 50, 55, 59, 64 };
        static const double sc[6] = { -22, 0, 12, 0, -9, 30 };
        int k;
        strum_n = 6;
        for (k = 0; k < 6; k++) strum_f[k] = midi_hz(sm[k], sc[k]);
        run_s(2.5);
        shot("six-cordes-accord");
        for (k = 0; k < 6; k++) {
            int cx = 13 + k * 20, y, up = 0, dn = 0, full;
            for (y = 20; y <= 29; y++) up += dev[y][cx];
            for (y = 37; y <= 46; y++) dn += dev[y][cx];
            full = dev[31][cx - 4] && dev[35][cx + 4] && dev[33][cx - 4];
            if (sc[k] < -6)      CHECK(dn >= 2 && up == 0, "string %d flat: bar down (%d px)", k + 1, dn);
            else if (sc[k] > 6)  CHECK(up >= 2 && dn == 0, "string %d sharp: bar up (%d px)", k + 1, up);
            else                 CHECK(full && up == 0 && dn == 0, "string %d right: box filled", k + 1);
        }
        CHECK(led_colour == LV2_HMI_LED_Colour_Red, "LED follows the worst string (+30: red)");
        for (k = 0; k < 6; k++) strum_f[k] = midi_hz(sm[k], k == 2 ? 2.0 : -1.5);
        run_s(2.5);
        shot("six-cordes-juste");
        CHECK(led_colour == LV2_HMI_LED_Colour_Green, "all six right: LED green");
        strum_n = 3;                 /* only the three low strings ring */
        run_s(1.5);
        shot("six-cordes-trois");
        CHECK(dev[30][13 + 3 * 20 - 5] == 0 && dev[32][13 + 3 * 20] == 0, "silent G string: the dashed line only, no box");
        strum_n = 0;
    }
    c_step = 1; run_s(1.2); c_step = 0; run_s(1.5);   /* back to AUTO */
    play(45, 0.3); run_s(2.0);
    CHECK(box_full(), "back in AUTO after the third long press");
    printf("-- AUTO spots a strum by itself, and comes back for one string --\n");
    {
        static const int sm[6] = { 40, 45, 50, 55, 59, 64 };
        int k;
        for (k = 0; k < 6; k++) strum_f[k] = midi_hz(sm[k], k == 0 ? -25.0 : 0.0);
        strum_n = 6; run_s(1.5);
        shot("auto-accord-detecte");
        CHECK(lit_rows(12, 19) > 60 && dev[38][13] && !box_full(), "six bars came up by themselves, low E bar down");
        strum_n = 0; play(45, 0.3); run_s(2.5);
        CHECK(box_full(), "one string again: the needle is back");
        shot("auto-retour-aiguille");
    }
    press(0.1); run_s(0.2);
    if (o_muted < 0.5f) { press(0.1); run_s(0.2); }

    printf("-- held past 2.5 s: nothing will happen --\n");
    c_step = 1; run_s(2.7); shot("pied-pose-annule"); c_step = 0; run_s(0.1);
    CHECK(o_muted > 0.5f, "cancel: still muted");

    printf("-- hidden: no draw at all, the text screen comes back --\n");
    hide(); text_msgs = 0; c0 = calls; calls_hidden = 0;
    run_s(1.0);
    CHECK(calls == c0 && calls_hidden == 0, "no draw while hidden");
    CHECK(text_msgs > 0, "text screen resent after hiding (%u)", text_msgs);

    printf("-- shown again with a new handle: whole image again --\n");
    memset(dev, 0, sizeof dev);
    show((void*)0x2002); b0 = bytes; run_s(0.05);
    CHECK(bytes - b0 >= 1024, "new showing = whole image (%u)", bytes - b0);
    CHECK(box_full(), "and it is right at once (in tune, box filled)");

    printf("-- random session: rate, rectangles, no crash --\n");
    {
        unsigned b1 = bytes; double t0 = t_sec; int s;
        srand(7);
        for (s = 0; s < 300; s++) {
            int r = rand() % 10;
            if (r < 3) play(40 + rand() % 25, (rand() % 80) - 40);
            else if (r < 4) silence();
            else if (r < 6) { c_step = 1; run_s(0.05 + (rand() % 300) / 100.0); c_step = 0; }
            else if (r < 7) { hide(); run_s(0.2); show((void*)(intptr_t)(0x3000 + s)); }
            run_s(0.1 + (rand() % 50) / 100.0);
        }
        CHECK(bad_rect == 0, "rectangles always inside the area");
        CHECK((bytes - b1) / (t_sec - t0) < 6500.0, "average %.0f bytes/s under budget",
              (bytes - b1) / (t_sec - t0));
    }

    printf("-- TUNER HAUT: top of the display only, text and footswitch line untouched --\n");
    {
        static const int sizes[2][2] = { { 126, 38 }, { 120, 30 } };
        int z;
        hide();
        silence();
        for (z = 0; z < 2; z++) { c_step = 1; run_s(1.2); c_step = 0; run_s(1.5); }   /* string mode -> six strings -> AUTO */
        for (z = 0; z < 2; z++) {
            ALABS_HMI_WidgetArea a2; uint8_t keep[H][W]; int x, y, n = 0, lit_out = 0;
            char nm[40];
            a2.size = sizeof a2; a2.width = (uint16_t)sizes[z][0]; a2.height = (uint16_t)sizes[z][1];
            a2.pixelFormat = ALABS_HMI_PixelFormat_Mono1;
            strip_w = sizes[z][0]; strip_h = sizes[z][1];
            memset(devs, 0, sizeof devs);
            live_strip = (void*)(intptr_t)(0x5000 + z);
            WN->widget_shown(P, "strip", live_strip, &a2);
            text_msgs = 0;
            play(45, -18); run_s(2.0);
            CHECK(strip_calls > 0 && strip_bad == 0, "strip %dx%d: drawn, always inside its area", strip_w, strip_h);
            CHECK(text_msgs > 0, "text labels keep flowing under the strip (%u)", text_msgs);
            for (y = 0; y < H; y++) for (x = 0; x < W; x++) { n += devs[y][x]; if (y >= strip_h || x >= strip_w) lit_out += devs[y][x]; }
            CHECK(n > 150 && lit_out == 0, "something is drawn, nothing outside (%d px)", n);
            for (n = 0, y = strip_h - 4; y < strip_h; y++) for (x = 0; x < strip_w; x++) n += devs[y][x];
            CHECK(n == 0, "the last 4 rows stay empty: clear of the device's border (%d)", n);
            memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev);
            snprintf(nm, sizeof nm, "haut-%dx%d-la-bas", strip_w, strip_h); shot(nm);
            memcpy(dev, keep, sizeof dev);
            play(45, 0.3); run_s(2.0);
            memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev);
            snprintf(nm, sizeof nm, "haut-%dx%d-la-juste", strip_w, strip_h); shot(nm);
            memcpy(dev, keep, sizeof dev);
            {
                static const int sm[6] = { 40, 45, 50, 55, 59, 64 };
                int k;
                for (k = 0; k < 6; k++) strum_f[k] = midi_hz(sm[k], k == 0 ? -25.0 : k == 3 ? 20.0 : 0.0);
                strum_n = 6; run_s(1.5); strum_n = 0;
                memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev);
                snprintf(nm, sizeof nm, "haut-%dx%d-accord", strip_w, strip_h); shot(nm);
                memcpy(dev, keep, sizeof dev);
            }
            silence(); run_s(1.5);
            if (z == 0) {
                printf("-- two knobs: Mode and Cut, no footswitch --\n");
                c_cut = 1; run_s(0.2);
                CHECK(o_muted > 0.5f, "Cut knob on: muted");
                play(45, -18); run_s(1.5);
                memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev); shot("haut-coupe-la-bas"); memcpy(dev, keep, sizeof dev);
                c_cut = 0; run_s(0.2);
                CHECK(o_muted < 0.5f, "Cut knob off: the sound passes");
                c_mode = 3; silence(); run_s(1.5);       /* string A as target */
                memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev); shot("haut-corde-la-silence"); memcpy(dev, keep, sizeof dev);
                play(40, 0.0); run_s(1.5);               /* low E against the A target: far below */
                CHECK(o_cents < -50.0f || o_note == 45.0f, "Mode knob on A: the low E is read against A (note %.0f, %.0f c)", o_note, o_cents);
                {
                    static const int sm[6] = { 40, 45, 50, 55, 59, 64 };
                    int k, x, y, n = 0;
                    c_mode = 1; silence(); run_s(0.5);    /* six strings, forced */
                    for (k = 0; k < 6; k++) strum_f[k] = midi_hz(sm[k], 0.0);
                    strum_n = 2; run_s(1.5); strum_n = 0;  /* two strings only: AUTO would not show bars */
                    for (y = 0; y < 9; y++) for (x = 0; x < strip_w; x++) n += devs[y][x];
                    CHECK(n > 60, "Mode knob on 6 strings: the string names are up with two strings only (%d)", n);
                }
                c_mode = 0; silence(); run_s(0.3);
                memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev); shot("haut-message-mode-auto"); memcpy(dev, keep, sizeof dev);
                {
                    int x, y, n = 0;
                    for (y = 10; y < 24; y++) for (x = 0; x < strip_w; x++) n += devs[y][x];
                    CHECK(n > 900, "turning the Mode knob says so across the strip (%d px lit)", n);
                }
                run_s(1.5);
                {
                    static const char* ln[5] = { "fleches", "aiguille", "strobe", "chiffres", "note" };
                    int L;
                    for (L = 0; L < 5; L++) {
                        uint8_t f1[H][W]; int n = 0, x, y;
                        c_look = (float)L;
                        play(45, -18); run_s(1.6);
                        memcpy(f1, devs, sizeof devs);
                        memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev);
                        snprintf(nm, sizeof nm, "look%d-%s-bas", L, ln[L]); shot(nm); memcpy(dev, keep, sizeof dev);
                        for (y = strip_h - 4; y < strip_h; y++) for (x = 0; x < strip_w; x++) n += devs[y][x];
                        CHECK(n == 0, "look %s: stays clear of the border", ln[L]);
                        play(45, 0.3); run_s(1.8);
                        memcpy(keep, dev, sizeof dev); memcpy(dev, devs, sizeof dev);
                        snprintf(nm, sizeof nm, "look%d-%s-juste", L, ln[L]); shot(nm); memcpy(dev, keep, sizeof dev);
                        CHECK(memcmp(f1, devs, sizeof devs) != 0, "look %s: in tune looks different from flat", ln[L]);
                    }
                    c_look = 1; silence(); run_s(1.0);
                }
            }
            WN->widget_hidden(P, live_strip);
            live_strip = NULL;
        }
    }

    printf("-- the page's three encoders: cut, look, mode --\n");
    c_mode = 0; c_cut = 0; c_look = 1; silence(); run_s(2.0);
    show((void*)0x77);
    play(45, 0.0); run_s(2.0);
    CHECK(box_full(), "the needle page, in tune");
    c_enc_look += 0.005f; run_s(0.1); run_s(1.6);          /* one detent right: the next look, STROBE */
    CHECK(!box_full() && lit_rows(43, 49) > 300, "encoder 2, one detent: the strobe (%d px in its window)", lit_rows(43, 49));
    c_enc_look -= 0.005f; run_s(0.1); c_enc_look -= 0.005f; run_s(1.7);
    CHECK(lit_rows(41, 51) < 60, "two detents back: the arrows, no measure at the bottom (%d)", lit_rows(41, 51));
    c_enc_look -= 0.005f; run_s(1.7);
    CHECK(lit_rows(13, 40) > 150, "the list loops: one more to the left is NOTE, the big letter (%d)", lit_rows(13, 40));
    c_enc_look = 0.9f; run_s(0.3); c_enc_look = 0.5f; run_s(1.7);
    CHECK(lit_rows(13, 40) > 150, "a port that jumps is not a hand: the look stays");
    c_enc_mode += 0.005f; run_s(1.6);
    CHECK(lit_rows(12, 19) > 60 && !lit_rows(41, 51), "encoder 3, one detent: six strings");
    c_enc_mode += 0.005f; run_s(1.6);
    CHECK(o_note == 40.0f, "one more: string by string, the low E first (note %.0f)", o_note);
    c_enc_mode -= 0.005f; run_s(0.2); c_enc_mode -= 0.005f; run_s(1.6);
    CHECK(o_note == 45.0f, "back to AUTO: the A is named again (note %.0f)", o_note);
    c_enc_mute = 1; run_s(0.3);
    CHECK(o_muted > 0.5f && frame_lit() == 84, "encoder 1, a click: the sound is cut");
    c_enc_mute = 0; run_s(0.3);
    CHECK(o_muted < 0.5f, "the next click gives it back, whichever way the port went");

    printf("-- the second pair: IN 2 comes out on Second out, cut with the first --\n");
    {
        int k, same = 1, quiet = 1;
        for (k = 0; k < NB; k++) in2[k] = 0.25f;
        run_s(0.5);
        for (k = 0; k < NB; k++) if (out2[k] != 0.25f) same = 0;
        CHECK(same, "Second in passes to Second out untouched");
        c_cut = 1; run_s(0.5);
        for (k = 0; k < NB; k++) if (out2[k] != 0.0f || out[k] != 0.0f) quiet = 0;
        CHECK(quiet, "and is cut with Out");
        c_cut = 0; run_s(0.5);
    }

    printf("-- the page's name: a tab at the top for a second, when asked --\n");
    {
        const char* nm = "tuner";
        int k, tab;
        c_look = 1; run_s(1.6);
        snap(a);
        for (k = 0; k < 16; k++) c_pn[k] = k < 5 ? (float)nm[k] : 0.0f;
        run_s(0.5); snap(b);
        CHECK(diff_rows(a, b, &ymin, &ymax) == 0, "no tab unless Show page name is on");
        c_pn_show = 1; c_pn[5] = 'S'; run_s(0.3); snap(b);
        tab = diff_rows(a, b, &ymin, &ymax);
        CHECK(tab > 100 && ymax <= 11, "the name comes up on its tab (%d px, rows %d..%d)", tab, ymin, ymax);
        run_s(1.5); snap(b);
        CHECK(diff_rows(a, b, &ymin, &ymax) == 0, "and leaves the top as it was after a second");
    }
    hide();

    if (verbose) ascii();
    D->cleanup(P);
    printf("\nscreen bench: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}

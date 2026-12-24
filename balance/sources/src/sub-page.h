/* sub-page.h — what a plugin made for a sub-page of the Dwarf shares: a drawn 128 x 64 picture and three
 * encoders that only turn. No footswitch: on the Dwarf the two feet belong to the page, the picture and
 * the encoders to the sub-page, so a plugin that asks for no foot can live on sub-page 2 or 3 of somebody
 * else's page.
 *
 *   SpScreen   the picture: drawn whole at most twenty times a second, sent by bands of eight rows cut to
 *              the bytes that changed and paid in tokens — a picture leaves whole or waits. Same mechanism
 *              and same figures as TRIO, Voice, Finisher (written once more here, with nothing of theirs
 *              that these plugins do not need: no name tab, no list).
 *   SpKnob     an encoder port (0..1, the host moves it by a notch per detent): read by detents.
 *   SpPort     a setting that both its port and an encoder write: the port wins when it changes, the
 *              encoder asks the host to move the port, and the echo is waited for.
 */
#ifndef SUB_PAGE_H
#define SUB_PAGE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <lv2/core/lv2.h>
#include "alabs-hmi-widgets.h"
#include "control-input-port-change-request.h"
#include "stage-kit.h"

#define SP_SYMBOL     "screen"
#define SP_PERIOD_S   0.050f    /* 20 pictures a second at most */
#define SP_RATE_BPS   6000.0f   /* bitmap bytes a second, sustained */
#define SP_BUCKET     1100.0f   /* one whole picture and a little more */

typedef struct {
    /* published by sp_shown() (not real time), read by run(): the geometry first, the handle last */
    ALABS_HMI_Widget handle;
    uint16_t pw, ph;
    /* run() only */
    ALABS_HMI_Widget last;               /* the handle of the showing in progress */
    uint16_t w, h;
    const ALABS_HMI_WidgetDraw* draw;    /* the host's feature, or NULL */
    uint8_t cur[RU_BYTES];               /* the picture wanted */
    uint8_t dev[RU_BYTES];               /* the picture the device has */
    int     virgin;                      /* device content unknown */
    int     band0;                       /* the band to resume from */
    float   since, tokens;
    uint32_t frames, sends, bytes, skipped;   /* measures, read by the tests */
} SpScreen;

/* the host's drawing feature, if it is there and complete */
static inline void sp_feature(SpScreen* f, const LV2_Feature* ft)
{
    if (!strcmp(ft->URI, ALABS_HMI__WidgetDraw) && ft->data) {
        const ALABS_HMI_WidgetDraw* wd = (const ALABS_HMI_WidgetDraw*)ft->data;
        if (wd->size >= ALABS_HMI_WIDGETDRAW_SIZE_BASE && wd->draw_bitmap) f->draw = wd;
    }
}

static inline int sp_band_span(const SpScreen* f, int band, int* c0, int* c1, int* y1)
{
    const int y0 = band * 8;
    int bw = ((int)f->w + 7) / 8;
    *y1 = y0 + 8; *c0 = RU_STRIDE; *c1 = -1;
    if (*y1 > (int)f->h) *y1 = (int)f->h;
    if (bw > RU_STRIDE) bw = RU_STRIDE;
    for (int y = y0; y < *y1; y++)
        for (int c = 0; c < bw; c++)
            if (f->cur[y * RU_STRIDE + c] != f->dev[y * RU_STRIDE + c]) {
                if (c < *c0) *c0 = c;
                if (c > *c1) *c1 = c;
            }
    return *c1 >= 0;
}

/* A picture leaves whole or waits: what changed is priced first, and if it cannot be paid nothing leaves —
   unless it is more than the bucket will ever hold; then it leaves by bands, and the unpaid band is where
   the next turn starts. */
static inline void sp_flush(SpScreen* f, ALABS_HMI_Widget wh, int mandatory)
{
    int nb = ((int)f->h + 7) / 8;
    uint8_t buf[8 * RU_STRIDE];
    if (nb > RU_H / 8) nb = RU_H / 8;
    if (!mandatory) {
        float total = 0.f;
        for (int band = 0; band < nb; band++) {
            int c0, c1, y1;
            if (sp_band_span(f, band, &c0, &c1, &y1)) total += (float)((c1 - c0 + 1) * (y1 - band * 8));
        }
        if (f->tokens < total && total <= SP_BUCKET) { f->skipped++; return; }
    }
    for (int i = 0; i < nb; i++) {
        int band = (f->band0 + i) % nb;
        int y0 = band * 8, y1, c0, c1;
        int bw = ((int)f->w + 7) / 8, stride, cost, width;
        if (bw > RU_STRIDE) bw = RU_STRIDE;
        if (!sp_band_span(f, band, &c0, &c1, &y1) && !mandatory) continue;
        if (mandatory) { c0 = 0; c1 = bw - 1; }
        stride = c1 - c0 + 1;
        cost = stride * (y1 - y0);
        if (!mandatory && (float)cost > f->tokens) { f->band0 = band; f->skipped++; return; }
        f->tokens -= (float)cost;
        if (f->tokens < 0.f) f->tokens = 0.f;
        for (int y = y0; y < y1; y++) memcpy(buf + (y - y0) * stride, f->cur + y * RU_STRIDE + c0, (size_t)stride);
        width = stride * 8;
        if (c0 * 8 + width > (int)f->w) width = (int)f->w - c0 * 8;
        f->draw->draw_bitmap(f->draw->handle, wh, (uint16_t)(c0 * 8), (uint16_t)y0, (uint16_t)width, (uint16_t)(y1 - y0), buf);
        for (int y = y0; y < y1; y++) memcpy(f->dev + y * RU_STRIDE + c0, f->cur + y * RU_STRIDE + c0, (size_t)stride);
        f->sends++;
        f->bytes += (uint32_t)cost;
    }
    f->band0 = 0;
}

/* From run(), every block. Returns 1 when a picture is due: the caller then draws it whole into f->cur
   (ru_begin(&c, f->cur, NULL)) and calls sp_send(). A new handle is a new showing: everything is to be
   sent again, and it is learnt HERE, not in sp_shown(), so that the picture and its copy are touched by
   run() only. */
static inline int sp_due(SpScreen* f, float dt)
{
    ALABS_HMI_Widget wh;
    if (!f->draw) return 0;
    wh = __atomic_load_n(&f->handle, __ATOMIC_ACQUIRE);
    if (!wh) { f->last = NULL; return 0; }
    if (wh != f->last) {
        f->last = wh;
        f->w = f->pw; f->h = f->ph;
        memset(f->dev, 0, RU_BYTES);
        f->virgin = 1;
        f->band0 = 0;
    }
    f->tokens += dt * SP_RATE_BPS;
    if (f->tokens > SP_BUCKET) f->tokens = SP_BUCKET;
    f->since += dt;
    if (f->since < SP_PERIOD_S && !f->virgin) return 0;
    f->since = 0.f;
    return 1;
}
static inline void sp_send(SpScreen* f)
{
    f->frames++;
    sp_flush(f, f->last, f->virgin);
    f->virgin = 0;
}

/* not real time: the handle is published LAST */
static inline void sp_shown(SpScreen* f, const char* symbol, ALABS_HMI_Widget wh, const ALABS_HMI_WidgetArea* area)
{
    uint16_t w = RU_W, h = RU_H;
    if (!wh || !symbol || strcmp(symbol, SP_SYMBOL)) return;
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, height) + sizeof(uint16_t)) { w = area->width; h = area->height; }
    if (area && area->size >= offsetof(ALABS_HMI_WidgetArea, pixelFormat) + sizeof(area->pixelFormat)
        && area->pixelFormat != ALABS_HMI_PixelFormat_Mono1) return;
    if (w == 0 || h == 0) return;
    if (w > RU_W) w = RU_W;
    if (h > RU_H) h = RU_H;
    f->pw = w; f->ph = h;
    __atomic_store_n(&f->handle, wh, __ATOMIC_RELEASE);
}
static inline void sp_hidden(SpScreen* f, ALABS_HMI_Widget wh)
{
    ALABS_HMI_Widget cur = __atomic_load_n(&f->handle, __ATOMIC_ACQUIRE);
    if (cur == wh) __atomic_store_n(&f->handle, (ALABS_HMI_Widget)NULL, __ATOMIC_RELEASE);
}

/* ------------------------------------------------------------ encoders --- */

#define SP_NOTCH_GUESS 0.005f   /* a detent, until a smaller jump is seen */
#define SP_NOTCH_FLOOR 0.0015f
#define SP_RESYNC_JUMP 0.30f    /* a jump this large is the host setting the port, not a hand */
#define SP_MAX_DETENTS 4
#define SP_FAST_S      0.060f   /* two detents closer than this: a flick of the wrist */

typedef struct { float last, notch, t_last; int have; } SpKnob;

static inline void sp_knob_init(SpKnob* k) { k->last = 0.f; k->have = 0; k->notch = SP_NOTCH_GUESS; k->t_last = -1.f; }

/* detents turned since the last block (signed), and whether the hand is going fast */
static inline int sp_detents(SpKnob* k, float v, float now, int* fast)
{
    float d = v - k->last, ad;
    int n;
    *fast = 0;
    if (!k->have) { k->have = 1; k->last = v; return 0; }
    if (d == 0.f) return 0;
    k->last = v;
    ad = d < 0.f ? -d : d;
    if (ad > SP_RESYNC_JUMP) return 0;
    if (ad < k->notch && ad >= SP_NOTCH_FLOOR) k->notch = ad;     /* the smallest jump ever seen is one detent */
    n = (int)(ad / k->notch + 0.5f); if (n < 1) n = 1; if (n > SP_MAX_DETENTS) n = SP_MAX_DETENTS;
    if (now - k->t_last < SP_FAST_S) *fast = 1;
    k->t_last = now;
    return d > 0.f ? n : -n;
}

/* --------------------------------------- a setting with two writers --- */

#define SP_ECHO_S 0.30f          /* how long the host is given to move a port we asked it to move */

typedef struct { float seen, wait; int have; } SpPort;

/* 1 when the port says something new (the first block included): the caller takes its value */
static inline int sp_port_news(SpPort* p, float v, float dt)
{
    if (!p->have) { p->have = 1; p->seen = v; p->wait = 0.f; return 1; }
    if (p->wait > 0.f) { p->wait -= dt; if (p->wait > 0.f) return 0; }
    if (v != p->seen) { p->seen = v; return 1; }
    return 0;
}
/* the encoder changed the setting: ask the host to move the port, and wait for the echo */
static inline void sp_port_ask(SpPort* p, const LV2_ControlInputPort_Change_Request* kx, uint32_t index, float v)
{
    if (kx && kx->request_change) kx->request_change(kx->handle, index, v);
    p->wait = SP_ECHO_S;
}

#endif

/* web-mirror.h — the drawn screen, carried to the web page of the pedal.
 *
 * What travels is the display list of remy-ui.h (some 250 bytes), on 32
 * control outputs, scr00..31: each value is 1 + index * 256 + one byte, and
 * output k, index i holds byte i * 32 + k of the list. An output says one
 * byte at a time, at most every `period` seconds: first the bytes the page
 * does not have (never sent, or changed since), walking on from the last one
 * said; when it has them all, every other turn it says the next byte again,
 * so that a value lost on the way is always repaired.
 *
 * The page proves it is there by a heartbeat (port web_watch, a number that
 * moves once a second). While it beats the list goes fast (WM_FAST_S); with
 * nobody watching it only trickles (WM_SLOW_S), enough for mod-ui to learn
 * the outputs. A heartbeat that starts again, or comes back after a silence,
 * is a new page: it knows nothing, everything is said again.
 */
#ifndef WEB_MIRROR_H
#define WEB_MIRROR_H
#include <stdint.h>
#include <string.h>

#define WM_PORTS    32
#define WM_BYTES    (WM_PORTS * 32)
#define WM_FAST_S   0.08          /* between two bytes of one output, watched */
#define WM_SLOW_S   1.0           /* and unwatched */
#define WM_GONE_S   3.0           /* no heartbeat for this long: nobody is there */
#define WM_NEVER    1.0e9         /* "since": no heartbeat ever seen */

typedef struct {
    uint8_t sent[WM_BYTES];       /* what the page has, as far as we said it */
    int     idle[WM_PORTS];       /* turns in a row with nothing new to say */
    uint8_t known[WM_BYTES];      /* said at least once to this page */
    double  wait[WM_PORTS];       /* time before the output speaks again */
    int     at[WM_PORTS];         /* where its walk through its 32 bytes stands */
    float   beat;                 /* the heartbeat last seen */
    double  since;                /* time since it last moved */
    int     fresh;                /* nothing read yet */
} WebMirror;

static inline void wm_init(WebMirror* w)
{
    memset(w, 0, sizeof *w);
    w->fresh = 1;
}

/* the heartbeat, once a block; returns whether a page is watching */
static inline int wm_watched(WebMirror* w, float beat, double dt)
{
    if (w->fresh) {
        w->fresh = 0; w->since = WM_NEVER; w->beat = beat;
        return 0;
    }
    if (beat == w->beat) {
        if (w->since >= WM_NEVER) return 0;
        w->since += dt;
        return w->since < WM_GONE_S;
    }
    if (beat < w->beat || w->since > WM_GONE_S) memset(w->known, 0, sizeof w->known);   /* a new page */
    w->since = 0.0;
    w->beat = beat;
    return 1;
}

/* one block: each output due says one byte of `list` (WM_BYTES) */
static inline void wm_send(WebMirror* w, const uint8_t* list, float* const* port, double dt, double period)
{
    for (int k = 0; k < WM_PORTS; ++k) {
        if (w->wait[k] > 0.0) { w->wait[k] -= dt; continue; }
        const int from = w->at[k];
        int said = 0;
        for (int i = from; i != from + 32; ++i) {
            const int index = i & 31, pos = k + index * 32;
            if (w->known[pos] && w->sent[pos] == list[pos]) continue;
            *port[k] = (float)(list[pos] + index * 256 + 1);
            w->at[k] = (index + 1) & 31;
            w->sent[pos] = list[pos];
            w->known[pos] = 1;
            w->idle[k] = 0;
            said = 1;
            break;
        }
        if (!said && ++w->idle[k] > 1) {           /* nothing new, twice: repeat the next one */
            *port[k] = (float)(w->sent[k + from * 32] + from * 256 + 1);
            w->at[k] = (from + 1) & 31;
            w->idle[k] = 0;
        }
        w->wait[k] = period;
    }
}

#endif /* WEB_MIRROR_H */

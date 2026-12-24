/* dwarf-tuner.c - LV2 wrapper. All the logic lives in tuner_core.c. */

#include <stdlib.h>
#include <string.h>

#include "lv2/lv2plug.in/ns/lv2core/lv2.h"
#include "lv2-hmi.h"
#include "tuner_core.h"
#include "tuner_screen.h"

#define PLUGIN_URI "http://moddevices.com/plugins/remy/dwarf-tuner-screen"

/* Version stamp: read it on both sides with
 *   grep -ao 'TUNERECRAN_BUILD[0-9A-Z_]*' dwarf-tuner-screen.so
 * so we never debug code that is not the code running. */
#ifndef TUNER_BUILD_TAG
#define TUNER_BUILD_TAG "TUNERECRAN_BUILD0_AARCH64_00000000"   /* the Makefile gives the real one */
#endif
__attribute__((used)) volatile const char BUILD_TAG[] = "BUILD_TAG=" TUNER_BUILD_TAG;

typedef enum {
    PORT_IN = 0,
    PORT_OUT,
    PORT_STEP,
    PORT_REF_A,
    PORT_LONG_MS,
    PORT_PROBE,
    PORT_CENTS,
    PORT_FREQ,
    PORT_STYLE,
    PORT_IN2,
    PORT_SOURCE,
    PORT_SEL,
    PORT_WHEEL,
    PORT_MUTE_ON,
    PORT_LOOK,
    PORT_MUTED,
    PORT_NOTE,
    PORT_MODE,
    PORT_CUT,
    PORT_OUT2,        /* BUILD13 */
    PORT_ENC_MUTE,    /* BUILD14: the three encoders of the drawn page */
    PORT_ENC_LOOK,
    PORT_ENC_MODE,
    PORT_PN_SHOW,     /* the page's name, on a tab over the picture */
    PORT_PN1_0,
    PORT_PN1_15 = PORT_PN1_0 + 15,
    PORT_COUNT
} PortIndex;

typedef struct {
    TunerCore* core;

    const float* in;
    const float* in2;
    float*       out;
    float*       out2;        /* no neutral cell: NULL when nobody listens */
    const float* enc_mute; const float* enc_look; const float* enc_mode;
    float sink_enc_mute, sink_enc_look, sink_enc_mode;
    const float* pn1[16];     /* NULL when not connected */
    const float* pn_show;

    /* What the page's encoders, the web page's knobs and the foot agree on: the look, the mode and the
       cut. The ports and the encoders are read by their CHANGES; the mode and the cut are taken back
       from the core every block, since the foot moves them too. */
    int   ctl_init;
    int   look_i, mode_i, cut_on;
    float enc_mute_seen, enc_look_seen, enc_mode_seen;
    float look_seen, mode_seen, cut_seen;
    const float* step;
    const float* ref_a;
    const float* long_ms;
    const float* probe;
    const float* style;
    const float* source;
    const float* sel;
    const float* wheel;
    const float* mute_on;
    const float* look;
    float*       cents;
    float*       freq;
    float*       muted;
    float*       note;

    /* neutral cells: an unconnected port must never be a null pointer */
    float sink_in, sink_in2, sink_step, sink_ref, sink_long, sink_probe;
    float sink_style, sink_source, sink_sel, sink_wheel, sink_mute_on, sink_look;
    const float* mode_sel; const float* cut;
    float sink_mode, sink_cut;
    float sink_out, sink_cents, sink_freq, sink_muted, sink_note;

    const LV2_HMI_WidgetControl* hmi;
    /* one addressing per drawable surface, plus the capabilities the host
     * reports for it: writing a field a widget does not have is a bug */
    LV2_HMI_Addressing addr[TUNER_SURF_COUNT];
    uint32_t           caps[TUNER_SURF_COUNT];

    /* the drawn screen (aLabs widget on Starless). While it is shown it
     * covers everything: labels, values and bars would only wear the
     * serial link, so they stop; the LED goes on. */
    TunerScreen scr;
    TunerScreen strip;     /* the top-only widget: text and footswitch line stay as they are */
    int         text_off;
    double      rate;
} Plugin;

static int surface_of_port(uint32_t index)
{
    switch (index) {
    case PORT_STEP:   return TUNER_SURF_MAIN;
    case PORT_SOURCE: return TUNER_SURF_SOURCE;
    case PORT_SEL:    return TUNER_SURF_SEL;
    case PORT_WHEEL:  return TUNER_SURF_WHEEL;
    default:          return -1;
    }
}

/* ---------------- HMI bridge ---------------- */

static void bridge_label(void* ctx, int surf, const char* label)
{
    if (tsc_visible(&((Plugin*)ctx)->scr)) return;
    Plugin* p = (Plugin*)ctx;
    if (p->hmi && p->addr[surf]
        && (p->caps[surf] & LV2_HMI_AddressingCapability_Label))
        p->hmi->set_label(p->hmi->handle, p->addr[surf], label);
}

static void bridge_value(void* ctx, int surf, const char* value)
{
    if (tsc_visible(&((Plugin*)ctx)->scr)) return;
    Plugin* p = (Plugin*)ctx;
    if (p->hmi && p->addr[surf]
        && (p->caps[surf] & LV2_HMI_AddressingCapability_Value))
        p->hmi->set_value(p->hmi->handle, p->addr[surf], value);
}

static void bridge_unit(void* ctx, int surf, const char* unit)
{
    if (tsc_visible(&((Plugin*)ctx)->scr)) return;
    Plugin* p = (Plugin*)ctx;
    if (p->hmi && p->addr[surf]
        && (p->caps[surf] & LV2_HMI_AddressingCapability_Unit))
        p->hmi->set_unit(p->hmi->handle, p->addr[surf], unit);
}

static void bridge_indicator(void* ctx, int surf, float pos)
{
    if (tsc_visible(&((Plugin*)ctx)->scr)) return;
    Plugin* p = (Plugin*)ctx;
    if (p->hmi && p->addr[surf]
        && (p->caps[surf] & LV2_HMI_AddressingCapability_Indicator))
        p->hmi->set_indicator(p->hmi->handle, p->addr[surf], pos);
}

static LV2_HMI_LED_Colour map_colour(TunerLed c)
{
    switch (c) {
    case TUNER_LED_RED:     return LV2_HMI_LED_Colour_Red;
    case TUNER_LED_GREEN:   return LV2_HMI_LED_Colour_Green;
    case TUNER_LED_BLUE:    return LV2_HMI_LED_Colour_Blue;
    case TUNER_LED_YELLOW:  return LV2_HMI_LED_Colour_Yellow;
    case TUNER_LED_CYAN:    return LV2_HMI_LED_Colour_Cyan;
    case TUNER_LED_MAGENTA: return LV2_HMI_LED_Colour_Magenta;
    case TUNER_LED_WHITE:   return LV2_HMI_LED_Colour_White;
    default:                return LV2_HMI_LED_Colour_Off;
    }
}

static void bridge_led(void* ctx, int surf, TunerLed c, int on, int off)
{
    Plugin* p = (Plugin*)ctx;
    if (p->hmi && p->addr[surf]
        && (p->caps[surf] & LV2_HMI_AddressingCapability_LED))
        p->hmi->set_led_with_blink(p->hmi->handle, p->addr[surf],
                                   map_colour(c), on, off);
}

static void bridge_popup(void* ctx, int surf, const char* title, const char* msg)
{
    if (tsc_visible(&((Plugin*)ctx)->scr)) return;
    Plugin* p = (Plugin*)ctx;
    if (p->hmi && p->addr[surf]
        && p->hmi->size >= LV2_HMI_WIDGETCONTROL_SIZE_POPUP_MESSAGE)
        p->hmi->popup_message(p->hmi->handle, p->addr[surf],
                              LV2_HMI_Popup_Style_Normal, title, msg);
}

static void attach_ui(Plugin* p)
{
    TunerUI ui;
    ui.ctx           = p;
    ui.set_label     = bridge_label;
    ui.set_value     = bridge_value;
    ui.set_unit      = bridge_unit;
    ui.set_indicator = bridge_indicator;
    ui.set_led       = bridge_led;
    ui.popup         = bridge_popup;
    tuner_set_ui(p->core, &ui);
}

static void hmi_addressed(LV2_Handle handle, uint32_t index,
                          LV2_HMI_Addressing addressing,
                          const LV2_HMI_AddressingInfo* info)
{
    Plugin* p = (Plugin*)handle;
    const int surf = surface_of_port(index);
    if (surf < 0) return;
    p->addr[surf] = addressing;
    p->caps[surf] = info ? info->caps : 0xFFFFFFFFu;
    attach_ui(p);   /* forces a full resend: the widget knows nothing yet */
}

static void hmi_unaddressed(LV2_Handle handle, uint32_t index)
{
    Plugin* p = (Plugin*)handle;
    const int surf = surface_of_port(index);
    if (surf < 0) return;
    p->addr[surf] = NULL;
    p->caps[surf] = 0;
}

static const LV2_HMI_PluginNotification kNotification = {
    hmi_addressed, hmi_unaddressed
};

/* ---------------- LV2 ---------------- */

static LV2_Handle instantiate(const LV2_Descriptor* descriptor,
                              double rate, const char* bundle_path,
                              const LV2_Feature* const* features)
{
    Plugin* p;
    int i;
    (void)descriptor; (void)bundle_path;

    p = (Plugin*)calloc(1, sizeof(Plugin));
    if (!p) return NULL;

    p->core = tuner_new(rate);
    if (!p->core) { free(p); return NULL; }
    p->rate = rate > 0.0 ? rate : 48000.0;
    tsc_init(&p->scr, NULL);
    tsc_init(&p->strip, NULL);
    p->strip.strip = 1;

    if (features) {
        for (i = 0; features[i]; ++i) {
            if (!strcmp(features[i]->URI, LV2_HMI__WidgetControl))
                p->hmi = (const LV2_HMI_WidgetControl*)features[i]->data;
            else if (!strcmp(features[i]->URI, ALABS_HMI__WidgetDraw) && features[i]->data) {
                const ALABS_HMI_WidgetDraw* wd = (const ALABS_HMI_WidgetDraw*)features[i]->data;
                if (wd->size >= ALABS_HMI_WIDGETDRAW_SIZE_BASE && wd->draw_bitmap) { p->scr.draw = wd; p->strip.draw = wd; }
            }
        }
    }

    p->in      = &p->sink_in;
    p->out     = &p->sink_out;
    p->step    = &p->sink_step;
    p->ref_a   = &p->sink_ref;
    p->long_ms = &p->sink_long;
    p->probe   = &p->sink_probe;
    p->style   = &p->sink_style;
    p->in2     = &p->sink_in2;
    p->source  = &p->sink_source;
    p->sel     = &p->sink_sel;
    p->wheel   = &p->sink_wheel;
    p->mute_on = &p->sink_mute_on;
    p->sink_mute_on = 1.0f;
    p->look = &p->sink_look;
    p->mode_sel = &p->sink_mode;
    p->cut = &p->sink_cut;
    p->muted = &p->sink_muted;
    p->note  = &p->sink_note;
    p->sink_look = 1.0f;
    p->enc_mute = &p->sink_enc_mute; p->enc_look = &p->sink_enc_look; p->enc_mode = &p->sink_enc_mode;
    p->sink_enc_look = 0.5f; p->sink_enc_mode = 0.5f;
    p->cents   = &p->sink_cents;
    p->freq    = &p->sink_freq;
    p->sink_ref  = 440.0f;
    p->sink_long = 400.0f;
    p->sink_style = 1.0f;

    attach_ui(p);
    return (LV2_Handle)p;
}

static void connect_port(LV2_Handle instance, uint32_t port, void* data)
{
    Plugin* p = (Plugin*)instance;
    switch ((PortIndex)port) {
    case PORT_IN:      p->in      = data ? (const float*)data : &p->sink_in;    break;
    case PORT_OUT:     p->out     = data ? (float*)data       : &p->sink_out;   break;
    case PORT_STEP:    p->step    = data ? (const float*)data : &p->sink_step;  break;
    case PORT_REF_A:   p->ref_a   = data ? (const float*)data : &p->sink_ref;   break;
    case PORT_LONG_MS: p->long_ms = data ? (const float*)data : &p->sink_long;  break;
    case PORT_PROBE:   p->probe   = data ? (const float*)data : &p->sink_probe; break;
    case PORT_CENTS:   p->cents   = data ? (float*)data       : &p->sink_cents; break;
    case PORT_FREQ:    p->freq    = data ? (float*)data       : &p->sink_freq;  break;
    case PORT_STYLE:   p->style   = data ? (const float*)data : &p->sink_style; break;
    case PORT_IN2:     p->in2     = data ? (const float*)data : &p->sink_in2;   break;
    case PORT_SOURCE:  p->source  = data ? (const float*)data : &p->sink_source;break;
    case PORT_SEL:     p->sel     = data ? (const float*)data : &p->sink_sel;   break;
    case PORT_WHEEL:   p->wheel   = data ? (const float*)data : &p->sink_wheel; break;
    case PORT_MUTE_ON: p->mute_on = data ? (const float*)data : &p->sink_mute_on; break;
    case PORT_LOOK:    p->look    = data ? (const float*)data : &p->sink_look;    break;
    case PORT_MUTED:   p->muted   = data ? (float*)data       : &p->sink_muted;   break;
    case PORT_NOTE:    p->note    = data ? (float*)data       : &p->sink_note;    break;
    case PORT_MODE:    p->mode_sel = data ? (const float*)data : &p->sink_mode;   break;
    case PORT_CUT:     p->cut     = data ? (const float*)data : &p->sink_cut;     break;
    case PORT_OUT2:     p->out2     = (float*)data; break;
    case PORT_ENC_MUTE: p->enc_mute = data ? (const float*)data : &p->sink_enc_mute; break;
    case PORT_ENC_LOOK: p->enc_look = data ? (const float*)data : &p->sink_enc_look; break;
    case PORT_ENC_MODE: p->enc_mode = data ? (const float*)data : &p->sink_enc_mode; break;
    case PORT_PN_SHOW:  p->pn_show  = (const float*)data; break;
    default:
        if (port >= PORT_PN1_0 && port <= PORT_PN1_15) p->pn1[port - PORT_PN1_0] = (const float*)data;
        break;
    }
}

static void activate(LV2_Handle instance)
{
    tuner_activate(((Plugin*)instance)->core);
}

/* One detent of a turning encoder: +1, -1, or 0 when the port did not move or jumped (a preset loading,
   the host putting it back: more than 0.3 of its travel is not a hand). */
static int detent(float now, float* seen)
{
    const float d = now - *seen;
    if (d == 0.0f) return 0;
    *seen = now;
    if (d > 0.3f || d < -0.3f) return 0;
    return d > 0.0f ? 1 : -1;
}

/* The look, the mode and the cut for this block. */
static void read_controls(Plugin* p, TunerCtl* c)
{
    const float look = *p->look, mode = *p->mode_sel, cut = *p->cut;
    const float em = *p->enc_mute > 0.5f ? 1.0f : 0.0f, el = *p->enc_look, eo = *p->enc_mode;
    if (!p->ctl_init) {
        p->ctl_init = 1;
        p->look_i = (int)(look + 0.5f); p->mode_i = (int)(mode + 0.5f); p->cut_on = cut > 0.5f;
        p->look_seen = look; p->mode_seen = mode; p->cut_seen = cut;
        p->enc_mute_seen = em; p->enc_look_seen = el; p->enc_mode_seen = eo;
    } else {
        TunerView v;
        int step;
        tuner_view(p->core, &v);
        p->cut_on = tuner_is_muted(p->core) != 0;
        p->mode_i = v.mode_poly ? 1 : v.mode_auto ? 0 : v.target + 2;
        if (look != p->look_seen) { p->look_seen = look; p->look_i = (int)(look + 0.5f); }
        if (mode != p->mode_seen) { p->mode_seen = mode; p->mode_i = (int)(mode + 0.5f); }
        if (cut != p->cut_seen)   { p->cut_seen = cut; p->cut_on = cut > 0.5f; }
        if (em != p->enc_mute_seen) { p->enc_mute_seen = em; p->cut_on = !p->cut_on; }   /* a click, either way */
        step = detent(el, &p->enc_look_seen);
        if (step) p->look_i = ((p->look_i + step) % 5 + 5) % 5;
        step = detent(eo, &p->enc_mode_seen);
        if (step) p->mode_i = (p->mode_i + step) & 7;
    }
    c->look = (float)p->look_i;
    c->mode_sel = (float)p->mode_i;
    c->cut = p->cut_on ? 1.0f : 0.0f;
}

/* The page's name as the web page left it: sixteen ports, a character each (capitals: the fonts have no
   small letters). When it changes the tab comes up - if pn_show asks for it. */
static void read_page_name(Plugin* p)
{
    char nm[17];
    const char* s = nm;
    int n = 0;
    for (; n < 16 && p->pn1[n]; n++) {
        int ch = (int)(*p->pn1[n] + 0.5f);
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        else if (ch < 32 || ch > 95) break;
        nm[n] = (char)ch;
    }
    while (n > 0 && nm[n - 1] == ' ') n--;
    nm[n] = 0;
    while (*s == ' ') s++;
    if (strcmp(p->scr.tag.name, s)) {
        memcpy(p->scr.tag.name, s, strlen(s) + 1);
        if (p->scr.tag.name[0]) p->scr.tag.fresh = 1;
    }
    p->scr.tag.show = p->pn_show && *p->pn_show > 0.5f;
}

static void run(LV2_Handle instance, uint32_t n_samples)
{
    Plugin*  p = (Plugin*)instance;
    TunerCtl c;
    TunerView v;

    c.step    = *p->step;
    c.ref_a   = *p->ref_a;
    c.long_ms = *p->long_ms;
    c.probe   = *p->probe;
    c.style   = *p->style;
    c.source  = *p->source;
    c.sel     = *p->sel;
    c.wheel   = *p->wheel;
    c.mute_on = *p->mute_on;
    read_controls(p, &c);

    /* an Out nobody connected is one float, not a buffer */
    tuner_run(p->core, p->in, p->in2, p->out != &p->sink_out ? p->out : NULL, p->out2, n_samples, &c, p->cents, p->freq);

    *p->muted = tuner_is_muted(p->core) ? 1.0f : 0.0f;
    *p->note  = (float)tuner_note_midi(p->core);

    tuner_view(p->core, &v);
    read_page_name(p);
    tsc_tick(&p->scr, &v, (double)n_samples / p->rate);
    tsc_tick(&p->strip, &v, (double)n_samples / p->rate);

    if (tsc_visible(&p->scr)) {
        p->text_off = 1;
    } else if (p->text_off) {
        p->text_off = 0;
        attach_ui(p);      /* the text screen starts again from nothing */
    }
}

static void cleanup(LV2_Handle instance)
{
    Plugin* p = (Plugin*)instance;
    tuner_free(p->core);
    free(p);
}

static void widget_shown(LV2_Handle h, const char* symbol, ALABS_HMI_Widget w,
                         const ALABS_HMI_WidgetArea* area)
{
    Plugin* p = (Plugin*)h;
    if (!p || !symbol) return;
    if (!strcmp(symbol, TSC_SYMBOL)) tsc_shown(&p->scr, w, area);
    else if (!strcmp(symbol, TSC_STRIP_SYMBOL)) tsc_shown(&p->strip, w, area);
}
static void widget_hidden(LV2_Handle h, ALABS_HMI_Widget w)
{
    Plugin* p = (Plugin*)h;
    if (!p) return;
    tsc_hidden(&p->scr, w);
    tsc_hidden(&p->strip, w);
}
static const ALABS_HMI_WidgetNotification kWidgetNotif = {
    sizeof(ALABS_HMI_WidgetNotification), widget_shown, widget_hidden
};

static const void* extension_data(const char* uri)
{
    if (!strcmp(uri, LV2_HMI__PluginNotification)) return &kNotification;
    if (!strcmp(uri, ALABS_HMI__WidgetNotification)) return &kWidgetNotif;
    return NULL;
}

static const LV2_Descriptor kDescriptor = {
    PLUGIN_URI, instantiate, connect_port, activate,
    run, NULL, cleanup, extension_data
};

LV2_SYMBOL_EXPORT
const LV2_Descriptor* lv2_descriptor(uint32_t index)
{
    return (index == 0) ? &kDescriptor : NULL;
}

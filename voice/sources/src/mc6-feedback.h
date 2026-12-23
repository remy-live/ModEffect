/* mc6-feedback.h — tells a Morningstar controller (MC6 PRO) which effects are on.
 *
 * The controller keeps a toggle state per preset switch (A..X). Two messages set it
 * from outside, on the controller's own MIDI channel:
 *     CC 2, value = preset - 1   Set Toggle   (the switch shows "on")
 *     CC 3, value = preset - 1   Clear Toggle (the switch shows "off")
 * The plugin sends one of them each time an effect changes, so the switches follow
 * whatever turned the effect on: the Dwarf's feet, the web page or a scene.
 *
 * Everything is said again one second after loading (the controller may have been
 * plugged before us), when the channel or a preset letter changes, and on demand.
 *
 * Shared with the Stage Looper, which speaks the same two messages.
 */
#ifndef MC6_FEEDBACK_H
#define MC6_FEEDBACK_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <lv2/atom/atom.h>
#include <lv2/urid/urid.h>
#include <lv2/midi/midi.h>

#define MC6_MAX_SWITCHES   12
#define MC6_PRESETS        24          /* A..X */
#define MC6_CC_SET_TOGGLE   2
#define MC6_CC_CLEAR_TOGGLE 3
#define MC6_HELLO_S         1.0        /* the first full report, after loading */

typedef struct {
    LV2_Atom_Sequence *out;            /* the plugin's MIDI output port */
    uint32_t  capacity;                /* bytes the host gave us this block */
    LV2_URID  urid_sequence, urid_midi;
    uint32_t  sent;                    /* messages written since loading */
    bool      hello_done;
    int       channel;                 /* as last seen, 1..16 */
    int       letter[MC6_MAX_SWITCHES];   /* as last seen, 0 = none */
    int       told[MC6_MAX_SWITCHES];     /* what the controller was last told: 0, 1, -1 = nothing yet */
    float     resend_last;
} Mc6;

static inline void mc6_init(Mc6 *mc, const LV2_URID_Map *map)
{
    memset(mc, 0, sizeof *mc);
    if (map) {
        mc->urid_sequence = map->map(map->handle, LV2_ATOM__Sequence);
        mc->urid_midi = map->map(map->handle, LV2_MIDI__MidiEvent);
    }
    for (int k = 0; k < MC6_MAX_SWITCHES; ++k) mc->told[k] = -1;
}

/* Call first in run(): the host hands the port over as an empty chunk whose size is
   the room we have; we turn it into an empty sequence. */
static inline void mc6_begin_block(Mc6 *mc)
{
    LV2_Atom_Sequence *seq = mc->out;
    if (!seq) return;
    mc->capacity = seq->atom.size + (uint32_t)sizeof(LV2_Atom);
    seq->atom.type = mc->urid_sequence;
    seq->atom.size = (uint32_t)sizeof(LV2_Atom_Sequence_Body);
    seq->body.unit = 0;
    seq->body.pad = 0;
}

static inline void mc6_send(Mc6 *mc, int channel, bool on, int letter)
{
    LV2_Atom_Sequence *seq = mc->out;
    const uint32_t need = (uint32_t)sizeof(LV2_Atom_Event) + 8u;     /* 3 bytes, padded to 8 */
    if (!seq || !mc->urid_midi) return;
    if ((uint32_t)sizeof(LV2_Atom) + seq->atom.size + need > mc->capacity) return;
    LV2_Atom_Event *ev = (LV2_Atom_Event *)(void *)((uint8_t *)(void *)seq + sizeof(LV2_Atom) + seq->atom.size);
    ev->time.frames = 0;
    ev->body.size = 3;
    ev->body.type = mc->urid_midi;
    uint8_t *d = (uint8_t *)(ev + 1);
    memset(d, 0, 8);
    d[0] = (uint8_t)(LV2_MIDI_MSG_CONTROLLER | (channel - 1));
    d[1] = on ? MC6_CC_SET_TOGGLE : MC6_CC_CLEAR_TOGGLE;
    d[2] = (uint8_t)(letter - 1);
    seq->atom.size += need;
    ++mc->sent;
}

/* Once a block, after the effects have taken their new state.
   elapsed_s  time since loading, at the end of this block
   channel    the controller's channel, 1..16
   letter[k]  the preset that shows switch k, 1..24, or 0 for none
   on[k]      the state of switch k
   resend     a control whose any change asks for a full report */
static inline void mc6_feedback(Mc6 *mc, double elapsed_s, int channel, const int *letter, const bool *on,
                                int n, float resend)
{
    if (n > MC6_MAX_SWITCHES) n = MC6_MAX_SWITCHES;
    if (channel < 1) channel = 1;
    if (channel > 16) channel = 16;
    if (!mc->hello_done) {
        if (elapsed_s < MC6_HELLO_S) { mc->resend_last = resend; return; }
        mc->hello_done = true;
        mc->channel = channel;
        for (int k = 0; k < n; ++k) { mc->letter[k] = letter[k]; mc->told[k] = -1; }
    }
    bool all = (resend != mc->resend_last) || channel != mc->channel;
    mc->resend_last = resend;
    mc->channel = channel;
    for (int k = 0; k < n; ++k)
        if (letter[k] != mc->letter[k]) { mc->letter[k] = letter[k]; all = true; }
    for (int k = 0; k < n; ++k) {
        const int now = on[k] ? 1 : 0;
        if (!all && mc->told[k] == now) continue;
        mc->told[k] = now;
        if (letter[k] >= 1 && letter[k] <= MC6_PRESETS) mc6_send(mc, channel, on[k], letter[k]);
    }
}

#endif

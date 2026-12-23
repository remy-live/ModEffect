function (event, funcs) {

    var NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];

    /* per-instance state lives on the display element, never in a global:
       several tuners on one board must not share a brain */
    function state (icon) {
        var dpy = icon.find ('[mod-role=dwt-display]');
        var st  = dpy.data ('dwtState');
        if (!st) {
            st = { cents: 0, freq: 0, note: 0, muted: 0 };
            dpy.data ('dwtState', st);
        }
        return st;
    }

    function paint (icon) {
        var st  = state (icon);
        var dpy = icon.find ('[mod-role=dwt-display]');
        var heard = (st.note > 0 && st.freq > 10);

        dpy.removeClass ('dwt-idle dwt-flat dwt-sharp dwt-good');

        if (!heard) {
            dpy.addClass ('dwt-idle');
            icon.find ('[mod-role=dwt-note]').text ('--');
            icon.find ('[mod-role=dwt-octave]').text ('');
            icon.find ('[mod-role=dwt-cents]').text ('--');
            icon.find ('[mod-role=dwt-freq]').text ('-- Hz');
        } else {
            var midi   = Math.round (st.note);
            var name   = NAMES[((midi % 12) + 12) % 12];
            var octave = Math.floor (midi / 12) - 1;
            var c      = st.cents;

            icon.find ('[mod-role=dwt-note]').text (name);
            icon.find ('[mod-role=dwt-octave]').text (String (octave));
            icon.find ('[mod-role=dwt-cents]').text ((c >= 0 ? '+' : '') + c.toFixed (1) + ' \u00A2');
            icon.find ('[mod-role=dwt-freq]').text (st.freq.toFixed (1) + ' Hz');

            /* same thresholds as the hardware: 4 cents either side is "in" */
            if (Math.abs (c) <= 4)  dpy.addClass ('dwt-good');
            else if (c < 0)         dpy.addClass ('dwt-flat');
            else                    dpy.addClass ('dwt-sharp');

            /* the needle spans -50..+50 cents across the scale */
            var pos = 50 + Math.max (-50, Math.min (50, c));
            icon.find ('[mod-role=dwt-needle]').css ('left', pos + '%');
        }

        if (st.muted > 0.5) dpy.addClass ('dwt-muted');
        else                dpy.removeClass ('dwt-muted');
    }

    function take (icon, symbol, value) {
        var st = state (icon);
        switch (symbol) {
            case 'cents': st.cents = value; break;
            case 'freq':  st.freq  = value; break;
            case 'note':  st.note  = value; break;
            case 'muted': st.muted = value; break;
            default: return false;
        }
        return true;
    }

    if (event.type == 'start') {
        var ports = event.ports;
        for (var i = 0; i < ports.length; i++) {
            take (event.icon, ports[i].symbol, ports[i].value);
        }
        paint (event.icon);
    }
    else if (event.type == 'change') {
        if (take (event.icon, event.symbol, event.value)) {
            paint (event.icon);
        }
    }
}

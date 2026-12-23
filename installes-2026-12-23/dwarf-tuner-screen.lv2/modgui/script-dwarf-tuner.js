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

    /* ---- PAGE NAME (shared, 2026-11-23) ----
       The names are sixteen ports of one character each (<base>_0 .. _15).
       The text fields of the settings (input.pn-name) are read every 300 ms
       from the root -- no event binding, mod-ui copies the DOM -- and only a
       field that changed is sent, character by character. pn-readout boxes
       show a monitored output (data-role = its symbol). */
    function pnState (icon) {
        var st = icon.data ('pnState');
        if (!st) { st = { v: {}, sent: {}, timer: null }; icon.data ('pnState', st); }
        return st;
    }
    function pnWord (st, base, n) {
        var s = '';
        for (var i = 0; i < n; i++) {
            var c = Math.round (st.v[base + '_' + i] || 0);
            if (c < 32 || c > 126) break;
            s += String.fromCharCode (c);
        }
        return s.replace (/\s+$/, '');
    }
    function pnClean (s, n) {
        return (s || '').toUpperCase ().replace (/[^ -_]/g, '').substr (0, n);
    }
    function pnTake (icon, symbol, value) {
        var st = pnState (icon);
        if (/^(pn[0-9]|np)_[0-9]+$/.test (symbol)) { st.v[symbol] = value; return true; }
        if (st.watch && st.watch.indexOf (symbol) >= 0) {
            st.v[symbol] = value;
            if (st.settings) st.settings.find ('.pn-readout[data-role=' + symbol + ']').text (String (Math.round (value)));
            return true;
        }
        return false;
    }
    function pnPoll (icon, settings) {
        var st = pnState (icon);
        settings.find ('input.pn-name').each (function () {
            var base = this.getAttribute ('data-base'), n = parseInt (this.getAttribute ('data-len') || '16', 10);
            var cur = pnWord (st, base, n);
            if (st.sent[base] === undefined) st.sent[base] = cur;
            if (document.activeElement !== this && this.value !== cur && st.sent[base] === cur) this.value = cur;
            var want = pnClean (this.value, n);
            if (want !== st.sent[base]) {
                for (var i = 0; i < n; i++) {
                    var code = i < want.length ? want.charCodeAt (i) : 0;
                    funcs.set_port_value (base + '_' + i, code);
                    st.v[base + '_' + i] = code;
                }
                st.sent[base] = want;
            }
        });
    }
    function pnStart (icon, settings, ports, watch) {
        var st = pnState (icon);
        st.watch = watch || [];
        st.settings = settings;
        for (var i = 0; i < ports.length; i++) pnTake (icon, ports[i].symbol, ports[i].value);
        if (st.timer) clearInterval (st.timer);
        if (!settings) return;
        /* a template that lists every port (mustache loop): hide the 16
           character ports and the copy of the switch outside our section */
        settings.find ('[mod-port-symbol]').each (function () {
            var sym = this.getAttribute ('mod-port-symbol');
            if (/^(pn[0-9]|np)_[0-9]+$/.test (sym) || (sym === 'pn_show' && !$(this).closest ('.pn-sec').length))
                $(this).closest ('.mod-knob, .mod-switch, .mod-enumerated, .mod-footswitch').hide ();
        });
        settings.find ('input.pn-name').each (function () {
            var base = this.getAttribute ('data-base'), n = parseInt (this.getAttribute ('data-len') || '16', 10);
            st.sent[base] = pnWord (st, base, n);
            this.value = st.sent[base];
        });
        st.watch.forEach (function (s) {
            if (st.v[s] !== undefined) settings.find ('.pn-readout[data-role=' + s + ']').text (String (Math.round (st.v[s])));
        });
        st.timer = setInterval (function () { pnPoll (icon, settings); }, 300);
    }
    /* ---- end PAGE NAME ---- */
    if (event.type == 'start') {
        pnStart(event.icon, event.settings, event.ports || [], []);
        var ports = event.ports;
        for (var i = 0; i < ports.length; i++) {
            take (event.icon, ports[i].symbol, ports[i].value);
        }
        paint (event.icon);
    }
    else if (event.type == 'change') {
        pnTake(event.icon, event.symbol, event.value);
        if (take (event.icon, event.symbol, event.value)) {
            paint (event.icon);
        }
    }
}

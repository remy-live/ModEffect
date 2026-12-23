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

    /* TUNER DUO: the three names (Out 1, Out 2, the page) are eight ports of
       one character each. The fields of the settings are read every 300 ms
       from the root (no event binding: mod-ui copies the DOM) and only a
       field that changed is sent, character by character. */
    var BASES = ['n1', 'n2', 'np'];
    function len (base) { return base === 'np' ? 16 : 8; }
    function names (icon) {
        var dpy = icon.find ('[mod-role=dwt-display]');
        var nm = dpy.data ('tdNames');
        if (!nm) { nm = { v: {}, sent: {}, timer: null }; dpy.data ('tdNames', nm); }
        return nm;
    }
    function word (nm, base) {
        var s = '';
        for (var i = 0; i < len (base); i++) {
            var c = Math.round (nm.v[base + '_' + i] || 0);
            if (c < 32 || c > 126) break;
            s += String.fromCharCode (c);
        }
        return s.replace (/\s+$/, '');
    }
    function clean (s, n) {
        s = (s || '').toUpperCase ().replace (/[^ -_]/g, '');
        return s.substr (0, n || 8);
    }
    function poll (icon, settings) {
        var nm = names (icon);
        if (!settings) return;
        settings.find ('input.td-name').each (function () {
            var base = this.getAttribute ('data-base'), cur = word (nm, base);
            if (nm.sent[base] === undefined) nm.sent[base] = cur;
            if (document.activeElement !== this && this.value !== cur && nm.sent[base] === cur) this.value = cur;
            var want = clean (this.value, len (base));
            if (want !== nm.sent[base]) {
                for (var i = 0; i < len (base); i++) {
                    var code = i < want.length ? want.charCodeAt (i) : 0;
                    funcs.set_port_value (base + '_' + i, code);
                    nm.v[base + '_' + i] = code;
                }
                nm.sent[base] = want;
            }
        });
    }

    if (event.type == 'start') {
        var ports = event.ports, nm = names (event.icon);
        for (var i = 0; i < ports.length; i++) {
            take (event.icon, ports[i].symbol, ports[i].value);
            if (/^(n[12p]_[0-7]|np_([89]|1[0-5]))$/.test (ports[i].symbol)) nm.v[ports[i].symbol] = ports[i].value;
        }
        paint (event.icon);
        if (nm.timer) clearInterval (nm.timer);
        var icon = event.icon, settings = event.settings;
        BASES.forEach (function (b) { nm.sent[b] = word (nm, b); });
        if (settings) settings.find ('input.td-name').each (function () { this.value = word (nm, this.getAttribute ('data-base')); });
        nm.timer = setInterval (function () {
            if (!document.body.contains (icon[0])) { clearInterval (nm.timer); return; }
            poll (icon, settings);
        }, 300);
    }
    else if (event.type == 'change') {
        if (/^(n[12p]_[0-7]|np_([89]|1[0-5]))$/.test (event.symbol || '')) { names (event.icon).v[event.symbol] = event.value; return; }
        if (take (event.icon, event.symbol, event.value)) {
            paint (event.icon);
        }
    }
}

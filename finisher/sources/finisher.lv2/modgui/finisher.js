/* FINISHER modgui — affichage des sorties surveillées (gr, favstate). API modgui v3. */
function (event, funcs) {
    function paint(icon, symbol, value) {
        if (symbol === 'gr') {
            var v = parseFloat(value); if (isNaN(v)) v = 0;
            var pct = Math.min(100, Math.max(0, -v / 6 * 100));
            icon.find('.fin-meter-bar').css('width', pct + '%');
            icon.find('.fin-meter-val').text(v.toFixed(1));
        } else if (symbol === 'favstate') {
            var s = Math.round(parseFloat(value));
            var el = icon.find('.fin-favstate');
            el.text(s === 1 ? '●' : (s === 2 ? '✱' : '○'));
            el.css('color', s === 1 ? '#3ccfc3' : (s === 2 ? '#f2a93b' : '#5c5f66'));
        }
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
    if (event.type === 'start') {
        pnStart(event.icon, event.settings, event.ports || [], []);
        var ports = event.ports || [];
        for (var i = 0; i < ports.length; i++) paint(event.icon, ports[i].symbol, ports[i].value);
    } else if (event.type === 'change') {
        pnTake(event.icon, event.symbol, event.value);
        paint(event.icon, event.symbol, event.value);
    }
}

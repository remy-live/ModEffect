/* EQ10S B33e -- page script, DRAWING ONLY. Every control is a MOD widget;
   this file never writes a port. It listens to the gains and Qs and draws the
   real response of the ten RBJ peaking filters, as the plugin computes them. */
function (event, funcs) {
    var N = 10, FREQ = [31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000];
    var GMIN = -12, GMAX = 12, SR = 48000, VW = 440, VH = 168, PTS = 110, GH = 140;
    function st(icon) {
        var s = icon.data('eqd');
        if (!s) { s = { g: [[], []], q: [[], []], input: 0, sel: -1 };
            for (var i = 0; i < 2; ++i) for (var b = 0; b < N; ++b) { s.g[i][b] = 0; s.q[i][b] = 1.4; }
            icon.data('eqd', s); }
        return s;
    }
    function co(gdb, q, f0) {
        if (gdb > -0.01 && gdb < 0.01) return null;
        var A = Math.pow(10, gdb / 40), w0 = 2 * Math.PI * f0 / SR, cw = Math.cos(w0), al = Math.sin(w0) / (2 * q), i0 = 1 / (1 + al / A);
        return { b0: (1 + al * A) * i0, b1: -2 * cw * i0, b2: (1 - al * A) * i0, a1: -2 * cw * i0, a2: (1 - al / A) * i0 };
    }
    function mag(c, w) {
        var cw = Math.cos(w), sw = Math.sin(w), c2 = Math.cos(2 * w), s2 = Math.sin(2 * w);
        var nr = c.b0 + c.b1 * cw + c.b2 * c2, ni = -c.b1 * sw - c.b2 * s2, dr = 1 + c.a1 * cw + c.a2 * c2, di = -c.a1 * sw - c.a2 * s2;
        var d = dr * dr + di * di; return d > 0 ? 10 * Math.log10((nr * nr + ni * ni) / d) : 0;
    }
    function paint(icon, s) {
        for (var i = 0; i < 2; ++i) {
            var cs = [], b, k, pts = [];
            for (b = 0; b < N; ++b) cs.push(co(s.g[i][b], s.q[i][b], FREQ[b]));
            for (k = 0; k < PTS; ++k) {
                var x = k / (PTS - 1), f = FREQ[0] / Math.SQRT2 * Math.pow(2, x * N), w = Math.min(2 * Math.PI * f / SR, Math.PI * 0.999), sum = 0;
                for (b = 0; b < N; ++b) if (cs[b]) sum += mag(cs[b], w);
                sum = Math.max(GMIN, Math.min(GMAX, sum));
                pts.push((x * VW).toFixed(1) + ',' + ((GMAX - sum) / (GMAX - GMIN) * VH).toFixed(1));
            }
            var tag = '[data-in="' + (i + 1) + '"]';
            icon.find('.eq-line' + tag).attr('points', pts.join(' '));
            icon.find('.eq-area' + tag).attr('d', 'M0,' + VH + ' L' + pts.join(' L') + ' L' + VW + ',' + VH + ' Z');
            var cols = icon.find('.eq-chan' + tag + ' .eq-col');
            for (b = 0; b < N; ++b) {
                var y = (GMAX - s.g[i][b]) / (GMAX - GMIN) * GH, z = GH / 2, col = cols.eq(b);
                col.find('.eq-pt').css('top', y + 'px');
                col.find('.eq-bar').css({ top: Math.min(y, z) + 'px', height: Math.abs(z - y) + 'px' });
                col.toggleClass('eq-sel', i === s.input && b === s.sel);
            }
            icon.find('.eq-chan' + tag).toggleClass('eq-chan-active', i === s.input);
            var t = (i === s.input && s.sel >= 0) ? s.sel : -1;
            icon.find('.eq-readout' + tag).text(t < 0 ? '' :
                (FREQ[t] >= 1000 ? FREQ[t] / 1000 + ' kHz' : FREQ[t] + ' Hz') + '  ' + (s.g[i][t] >= 0 ? '+' : '') + s.g[i][t].toFixed(1) + ' dB  Q ' + s.q[i][t].toFixed(1));
        }
    }
    function take(s, sym, v) {
        var m = /^gain(2?)_(\d+)$/.exec(sym);
        if (m) { s.g[m[1] ? 1 : 0][+m[2] - 1] = v; return true; }
        m = /^q(2?)_(\d+)$/.exec(sym);
        if (m) { s.q[m[1] ? 1 : 0][+m[2] - 1] = v; return true; }
        if (sym === 'input') { s.input = Math.round(v); return true; }
        if (sym === 'cur_band') { s.sel = (v >= 0 && v < N) ? Math.round(v) : -1; return true; }
        return false;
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
        var s = st(event.icon);
        for (var k = 0; event.ports && k < event.ports.length; ++k) take(s, event.ports[k].symbol, event.ports[k].value);
        paint(event.icon, s);
    } else if (event.type === 'change') {
        pnTake(event.icon, event.symbol, event.value);
        var s2 = st(event.icon);
        if (take(s2, event.symbol, event.value)) paint(event.icon, s2);
    }
}

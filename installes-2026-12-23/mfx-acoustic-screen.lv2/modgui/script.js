/* MFX ACOUSTIC B25 -- page script: the Dwarf's screen, drawn from its DISPLAY LIST.
   The plugin writes down what it draws (remy-ui.h: rectangles, texts, dotted
   lines, circles, arcs) and sends that short list -- some 250 bytes -- on the
   32 outputs scr00..31, only while this page beats on web_watch. Each value
   is 1 + index * 256 + one byte; port k, index i = byte i * 32 + k.
   Bytes 0-1 = length, 2-3 = Fletcher-16: the page draws a list only when it
   is whole and right, otherwise it keeps the last good one. No pixels: the
   page draws the shapes with its own lines and letters. */
function (event, funcs) {
    var icon = event.icon;
    var NS = 'http://www.w3.org/2000/svg';
    var LIT = '#dff2ff', DARK = '#04070a';
    /* the four fonts of the charter: advance, first lit row, capital height, glyph width */
    var FONT = [ { adv: 4, top: 0, cap: 5, gw: 3, w: 400 },
                 { adv: 5, top: 1, cap: 6, gw: 4, w: 400 },
                 { adv: 6, top: 2, cap: 8, gw: 5, w: 700 },
                 { adv: 6, top: 0, cap: 7, gw: 5, w: 400 } ];
    function st() {
        var s = icon.data('mwl');
        if (!s) { s = { b: new Uint8Array(1024), dirty: false, beat: 0, last: -1 }; icon.data('mwl', s); }
        return s;
    }
    function el(name, at) {
        var e = document.createElementNS(NS, name);
        for (var k in at) e.setAttribute(k, at[k]);
        return e;
    }
    function ink(v) { return v == 0 ? DARK : LIT; }
    function blend(e, v) { if (v == 2) e.setAttribute('style', 'mix-blend-mode:difference'); return e; }
    function paint(s) {
        s.dirty = false;
        var b = s.b, n = b[0] | (b[1] << 8), i, a = 0, c = 0;
        if (n <= 0 || n > 1020) return;
        for (i = 4; i < 4 + n; i++) { a = (a + b[i]) % 255; c = (c + a) % 255; }
        if (a != b[2] || c != b[3]) return;                 /* not whole yet */
        var key = a * 256 + c + n * 65536;
        if (key === s.last) return;
        s.last = key;
        var svg = icon.find('svg.mw-scr')[0];
        if (!svg) return;
        var g = el('g', { 'shape-rendering': 'crispEdges' });
        g.appendChild(el('rect', { x: 0, y: 0, width: 128, height: 64, fill: DARK }));
        i = 4;
        var end = 4 + n;
        while (i < end) {
            var op = b[i];
            if (op === 1) {                                  /* rectangle */
                g.appendChild(blend(el('rect', { x: b[i+1], y: b[i+2], width: b[i+3], height: b[i+4], fill: ink(b[i+5]) }), b[i+5]));
                i += 6;
            } else if (op === 2) {                           /* text */
                var F = FONT[b[i+1] & 3], v = b[i+2], x = b[i+3] - 64, y = b[i+4] - 64, m = b[i+5], t = '';
                for (var j = 0; j < m; j++) t += String.fromCharCode(b[i+6+j]);
                if (t.replace(/ /g, '').length) {
                    var w = (m - 1) * F.adv + F.gw;
                    var tx = el('text', { x: x, y: y + F.top + F.cap, fill: ink(v), 'font-size': (F.cap / 0.72).toFixed(2),
                                          'font-family': 'DejaVu Sans Mono, Menlo, Consolas, monospace', 'font-weight': F.w,
                                          textLength: w, lengthAdjust: 'spacingAndGlyphs' });
                    tx.setAttribute('xml:space', 'preserve');
                    tx.textContent = t;
                    g.appendChild(blend(tx, v));
                }
                i += 6 + m;
            } else if (op === 3) {                           /* dotted line */
                var dx = b[i+2] - 64, dy = b[i+3] - 64, len = b[i+4];
                g.appendChild(b[i+1]
                    ? el('line', { x1: dx + 0.5, y1: dy, x2: dx + 0.5, y2: dy + len, stroke: LIT, 'stroke-width': 1, 'stroke-dasharray': '1 1' })
                    : el('line', { x1: dx, y1: dy + 0.5, x2: dx + len, y2: dy + 0.5, stroke: LIT, 'stroke-width': 1, 'stroke-dasharray': '1 1' }));
                i += 5;
            } else if (op === 4) {                           /* circle */
                var ci = el('circle', { cx: b[i+1] - 64 + 0.5, cy: b[i+2] - 64 + 0.5, r: b[i+3], fill: 'none', stroke: LIT, 'stroke-width': 1 });
                if (b[i+4]) ci.setAttribute('stroke-dasharray', '1 1.5');
                g.appendChild(ci);
                i += 5;
            } else if (op === 5) {                           /* a ring's arc: from the top, clockwise */
                var cx = b[i+1] - 64 + 0.5, cy = b[i+2] - 64 + 0.5, r = b[i+3] - 3, k = b[i+4] / 192;
                if (k > 0) {
                    var e0 = Math.min(k, 0.9999) * 2 * Math.PI;
                    var d = 'M ' + cx + ' ' + (cy - r) + ' A ' + r + ' ' + r + ' 0 ' + (k > 0.5 ? 1 : 0) + ' 1 ' +
                            (cx + r * Math.sin(e0)).toFixed(2) + ' ' + (cy - r * Math.cos(e0)).toFixed(2);
                    var arc = el('path', { d: d, fill: 'none', stroke: LIT, 'stroke-width': 3 });
                    if (b[i+5]) arc.setAttribute('stroke-dasharray', (r * 2 * Math.PI / 16 * 0.75).toFixed(2) + ' ' + (r * 2 * Math.PI / 16 * 0.25).toFixed(2));
                    g.appendChild(arc);
                }
                i += 6;
            } else break;                                    /* unknown: stop there */
        }
        while (svg.firstChild) svg.removeChild(svg.firstChild);
        svg.appendChild(g);
        icon.find('.mw-bezel').addClass('mw-live');
    }
    function take(s, sym, v) {
        var mm = /^scr(\d\d)$/.exec(sym);
        if (!mm || !(v >= 1)) return false;
        var k = +mm[1], x = Math.round(v) - 1, i = Math.floor(x / 256), d = x % 256;
        if (i < 0 || i >= 32) return false;
        s.b[i * 32 + k] = d;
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
    if (event.type === 'start') {
        pnStart(icon, event.settings, event.ports || [], ['mc_diag']);
        var s = st();
        for (var q = 0; event.ports && q < event.ports.length; ++q) take(s, event.ports[q].symbol, event.ports[q].value);
        paint(s);
        /* the heartbeat: 1, 2, 3 ... from this page's opening; the plugin sends
           only while it beats, and sends everything again when it restarts */
        if (s.timer) clearInterval(s.timer);
        if (s.frame) clearInterval(s.frame);
        s.beat = 0;
        s.t0 = Date.now();
        /* B69b: beat only when the host surely has this plugin. Each beat is a
           POST /effect/parameter/set: sent while the Dwarf boots or loads a
           pedalboard, the host does not know the instance yet and every beat
           came back as "Couldn't address parameter, server error". */
        s.timer = setInterval(function () {
            if (!icon.closest('body').length) { clearInterval(s.timer); clearInterval(s.frame); return; }
            if (Date.now() - s.t0 < 6000) return;                       /* let the pedalboard finish loading */
            if (typeof ws === 'undefined' || !ws || ws.readyState !== 1) { s.t0 = Date.now(); return; }   /* mod-ui not connected */
            if (document.hidden) return;                                 /* nobody looks */
            /* B70: and only once the host has shown us this plugin's outputs
               (the plugin trickles them even unwatched): proof it knows it */
            if (!s.seen) return;
            if (typeof pb_loading !== 'undefined' && pb_loading) return;
            var inst = icon.attr('mod-instance') || icon.closest('[mod-instance]').attr('mod-instance');
            if (!inst || !$('.mod-pedal[mod-instance="' + inst + '"]').length) return;
            s.beat = (s.beat % 999999) + 1;
            try { funcs.set_port_value('web_watch', s.beat); } catch (e) {}
            if (s.beat > 8 && s.last < 0) icon.find('.mw-wait').text('RESTART THE DWARF');   /* an old binary still loaded */
        }, 1000);
        s.frame = setInterval(function () { if (s.dirty) paint(s); }, 50);
    } else if (event.type === 'change') {
        pnTake(icon, event.symbol, event.value);
        var s2 = st();
        if (take(s2, event.symbol, event.value)) { s2.dirty = true; s2.seen = true; }
    }
}

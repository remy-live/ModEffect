/* ------------------------------------------------------------------
   EQ10 -- mod-ui web interface

   Two stacked graphs, one per input, each with its own factory preset
   list. Everything the page does, it does by moving the plugin's real
   control ports: there is no hidden state here, so the pedalboard, a
   snapshot, the Dwarf's encoders and this page all agree.

   Facts about mod-ui this file is built on (each one learned the hard
   way in earlier builds):
     - a value written with funcs.set_port_value does NOT come back as a
       'change' event, so every write is followed by our own redraw;
     - monitoredOutputs arrive through the same 'change' switch as the
       input ports;
     - event.icon is a jQuery object.
   ------------------------------------------------------------------ */

function(event, funcs) {

    /* mod-ui loads jQuery globally; both spellings are in use depending on
       the version, so take whichever is there. */
    var JQ = window.jQuery || window.$;

    /* ------------------------------------------------------ constants -- */

    var N_BANDS = 10;
    var FREQ = [31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000];
    var GMIN = -12.0, GMAX = 12.0;        /* dB, matches the plugin        */
    var QMIN = 0.5,  QMAX = 8.0;
    var VMIN = -24.0, VMAX = 6.0;
    var SR = 48000;                        /* the Dwarf runs at 48 kHz     */
    var GRAPH_W = 440, GRAPH_H = 168;      /* the svg viewBox              */
    var PTS = 221;                         /* curve resolution             */

    /* the same eight curves as presets.ttl, so the list on the page and
       the host's own preset list say the same thing -- but here they can
       be applied to either input, which a host preset cannot do. */
    var FACT_NAME = ['Plat', 'Guitare acoustique', 'Guitare anti-larsen',
                     'Percussion caisse', 'Voix', 'Voix grave',
                     'Micro dynamique', 'Micro statique'];
    var FACT_G = [
        [  0,   0,   0,   0,  0, 0,  0,   0,  0,   0  ],
        [ -6,  -4,  -3,  -2.5, -1, -2, -3,  1.5, 2,   1  ],
        [-12,  -9,  -6,  -3,  0, 0, -1,   0,  1,   0  ],
        [ -3,   4,   3,  -3, -2, 0,  1,   3,  3,   1  ],
        [ -9,  -6,  -3,  -2,  0, 1,  2.5, 3,  2,   1  ],
        [ -9,  -4,   1,  -2, -1, 1,  3,   3.5, 2.5, 1  ],
        [ -6,  -3,   0,  -1,  0, 1,  2,   3,  4,   3  ],
        [ -6,  -3,  -1,  -1,  0, 0,  1,   0, -2,  -3  ]
    ];
    var FACT_Q = [
        [1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4],
        [1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 2.8, 1.4, 1.4, 1.4],
        [1.4, 1.4, 2.0, 2.0, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4],
        [1.4, 2.0, 2.0, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4],
        [1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4],
        [1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4],
        [1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4],
        [1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4, 1.4]
    ];

    /* port symbol for band b of input i (i = 0 or 1) */
    function gsym(i, b) { return i ? ('gain2_' + (b + 1)) : ('gain_' + (b + 1)); }
    function qsym(i, b) { return i ? ('q2_'    + (b + 1)) : ('q_'    + (b + 1)); }

    function clamp(v, lo, hi) { return v < lo ? lo : (v > hi ? hi : v); }
    function round1(v) { return Math.round(v * 10) / 10; }

    /* ---------------------------------------------------------- state -- */
    /* kept on the icon element: one page can be open several times, and a
       module-level variable would be shared between them. */

    function st(icon) {
        var s = icon.data('eq10');
        if (!s) {
            s = {
                g: [[], []], q: [[], []],
                vol: 0, input: 0, link: 0,
                sel: 0,                 /* band under the Dwarf's cursor   */
                touched: [0, 0],        /* last band touched on this page  */
                armed: false,           /* STORE waiting for a slot        */
                mem: -1,                /* memory slot on display          */
                busy: false
            };
            for (var i = 0; i < 2; ++i)
                for (var b = 0; b < N_BANDS; ++b) { s.g[i][b] = 0; s.q[i][b] = 1.4; }
            icon.data('eq10', s);
        }
        return s;
    }

    /* ------------------------------------------------- the eq response -- */

    /* RBJ peaking biquad, the same coefficients the plugin computes, then
       |H(e^jw)| evaluated point by point. Doing it honestly rather than
       drawing bell-shaped guesses means the picture matches the sound. */
    function coeffs(gdb, q, f0) {
        if (gdb > -0.01 && gdb < 0.01) return null;
        var A = Math.pow(10, gdb / 40);
        var w0 = 2 * Math.PI * f0 / SR;
        var cw = Math.cos(w0), sw = Math.sin(w0);
        var al = sw / (2 * q);
        var a0 = 1 + al / A, inv = 1 / a0;
        return {
            b0: (1 + al * A) * inv,
            b1: (-2 * cw)    * inv,
            b2: (1 - al * A) * inv,
            a1: (-2 * cw)    * inv,
            a2: (1 - al / A) * inv
        };
    }

    function mag_db(cs, w) {
        var cw = Math.cos(w), sw = Math.sin(w);
        var c2 = Math.cos(2 * w), s2 = Math.sin(2 * w);
        var nr = cs.b0 + cs.b1 * cw + cs.b2 * c2;
        var ni =       - cs.b1 * sw - cs.b2 * s2;
        var dr = 1     + cs.a1 * cw + cs.a2 * c2;
        var di =       - cs.a1 * sw - cs.a2 * s2;
        var n = nr * nr + ni * ni, d = dr * dr + di * di;
        if (d <= 0) return 0;
        return 10 * Math.log10(n / d);      /* 10*log10 of a power ratio   */
    }

    /* x in [0,1] across the graph -> frequency. Ten octaves, arranged so
       band b sits exactly in the middle of column b. */
    function x_to_freq(x) {
        return FREQ[0] / Math.SQRT2 * Math.pow(2, x * N_BANDS);
    }

    function curve_points(s, i) {
        var cs = [], b;
        for (b = 0; b < N_BANDS; ++b) cs.push(coeffs(s.g[i][b], s.q[i][b], FREQ[b]));
        var out = [], k;
        for (k = 0; k < PTS; ++k) {
            var x = k / (PTS - 1);
            var f = x_to_freq(x);
            var w = 2 * Math.PI * f / SR;
            if (w > Math.PI * 0.999) w = Math.PI * 0.999;
            var sum = 0;
            for (b = 0; b < N_BANDS; ++b) if (cs[b]) sum += mag_db(cs[b], w);
            sum = clamp(sum, GMIN, GMAX);
            var px = x * GRAPH_W;
            var py = (GMAX - sum) / (GMAX - GMIN) * GRAPH_H;
            out.push(px.toFixed(1) + ',' + py.toFixed(1));
        }
        return out.join(' ');
    }

    /* ---------------------------------------------------------- paint -- */

    function fmt_db(v) { return (v >= 0 ? '+' : '') + v.toFixed(1) + ' dB'; }
    function fmt_hz(f) { return f >= 1000 ? (f / 1000) + ' kHz' : f + ' Hz'; }

    function paint_chan(icon, s, i) {
        var cols = icon.find('.eq10-cols[data-in="' + (i + 1) + '"]').children();
        var b;
        for (b = 0; b < N_BANDS; ++b) {
            var col = cols.eq(b);
            if (!col.length) continue;
            var g = s.g[i][b];
            var zero = GRAPH_H / 2;
            var y = (GMAX - g) / (GMAX - GMIN) * GRAPH_H;
            var bar = col.find('.eq10-bandbar');
            bar.css({ top: Math.min(y, zero) + 'px',
                      height: Math.abs(zero - y) + 'px' });
            col.find('.eq10-dot').css({ top: y + 'px' });
            /* the selected band is only meaningful on the active input */
            var on = (i === s.input && b === s.sel);
            col.toggleClass('eq10-col-sel', on);
        }

        icon.find('.eq10-line[data-in="' + (i + 1) + '"]')
            .attr('points', curve_points(s, i));

        /* the readout follows the Dwarf's own cursor on the active input,
           and whatever the mouse last touched on the other one */
        var t = (i === s.input && s.sel >= 0) ? s.sel : s.touched[i];
        icon.find('.eq10-readout[data-in="' + (i + 1) + '"]').text(
            fmt_hz(FREQ[t]) + '   ' + fmt_db(s.g[i][t]) +
            '   Q ' + s.q[i][t].toFixed(1));

        icon.find('.eq10-chan[data-in="' + (i + 1) + '"]')
            .toggleClass('eq10-chan-active', i === s.input);
    }

    function paint_bar(icon, s) {
        icon.find('.eq10-insbtn').each(function () {
            var e = JQ(this);
            e.toggleClass('eq10-on', parseInt(e.attr('data-sel'), 10) === s.input);
        });
        var lk = icon.find('.eq10-link');
        lk.toggleClass('eq10-on', s.link > 0.5);
        lk.text(s.link > 0.5 ? 'STEREO' : 'SEPARE');

        icon.find('.eq10-store').toggleClass('eq10-armed', s.armed);
        icon.find('.eq10-mem').each(function () {
            var e = JQ(this);
            e.toggleClass('eq10-mem-cur',
                          parseInt(e.attr('data-mem'), 10) === s.mem);
        });

        var t = (s.vol - VMIN) / (VMAX - VMIN);
        icon.find('.eq10-volfill').css('width', (t * 100).toFixed(1) + '%');
        icon.find('.eq10-volval').text(fmt_db(s.vol));
    }

    function paint(icon, s) {
        paint_chan(icon, s, 0);
        paint_chan(icon, s, 1);
        paint_bar(icon, s);
    }

    /* ----------------------------------------------------- port writes -- */

    function put(icon, s, sym, val) {
        funcs.set_port_value(sym, val);
        /* our own writes never echo back as a 'change', so the cache has
           to be moved by hand -- same folding as an incoming change */
        take(s, sym, val);
    }

    function set_gain(icon, s, i, b, v) {
        v = round1(clamp(v, GMIN, GMAX));
        if (v === s.g[i][b]) return;
        put(icon, s, gsym(i, b), v);
        if (s.link > 0.5) put(icon, s, gsym(1 - i, b), v);
        s.touched[i] = b;
        paint(icon, s);
    }

    function set_q(icon, s, i, b, v) {
        v = round1(clamp(v, QMIN, QMAX));
        if (v === s.q[i][b]) return;
        put(icon, s, qsym(i, b), v);
        if (s.link > 0.5) put(icon, s, qsym(1 - i, b), v);
        s.touched[i] = b;
        paint(icon, s);
    }

    function apply_factory(icon, s, i, n) {
        for (var b = 0; b < N_BANDS; ++b) {
            put(icon, s, gsym(i, b), FACT_G[n][b]);
            put(icon, s, qsym(i, b), FACT_Q[n][b]);
            if (s.link > 0.5) {
                put(icon, s, gsym(1 - i, b), FACT_G[n][b]);
                put(icon, s, qsym(1 - i, b), FACT_Q[n][b]);
            }
        }
        paint(icon, s);
    }

    /* Storing into a slot other than the one on display needs care: the
       plugin recalls a memory the moment `preset` moves, which would wipe
       the curve we are trying to keep. So: move to the slot, write the
       curve back over what the recall just loaded, then pulse `store`.
       The delays keep the three steps in separate run() cycles. */
    function store_into(icon, s, slot) {
        if (s.busy) return;
        s.busy = true;
        var i = s.input, keep_g = s.g[i].slice(), keep_q = s.q[i].slice();
        var pulse = function () {
            funcs.set_port_value('store', 1);
            window.setTimeout(function () {
                funcs.set_port_value('store', 0);
                s.mem = slot; s.armed = false; s.busy = false;
                paint(icon, s);
            }, 80);
        };
        if (slot === s.mem) { pulse(); return; }
        funcs.set_port_value('preset', slot);
        window.setTimeout(function () {
            for (var b = 0; b < N_BANDS; ++b) {
                put(icon, s, gsym(i, b), keep_g[b]);
                put(icon, s, qsym(i, b), keep_q[b]);
            }
            paint(icon, s);
            window.setTimeout(pulse, 180);
        }, 180);
    }

    function recall(icon, s, slot) {
        funcs.set_port_value('preset', slot);
        s.mem = slot;
        paint(icon, s);
        /* the plugin pushes the recalled curve back onto the ports, and
           those arrive as ordinary 'change' events, so nothing else to do */
    }

    /* ------------------------------------------------------------ wire -- */

    function build(icon, s) {
        var $ = JQ;
        var i, b;

        for (i = 0; i < 2; ++i) {
            var holder = icon.find('.eq10-cols[data-in="' + (i + 1) + '"]');
            holder.empty();
            for (b = 0; b < N_BANDS; ++b) {
                $('<div class="eq10-col">' +
                  '<div class="eq10-bandbar"></div><div class="eq10-dot"></div>' +
                  '</div>')
                    .css('left', (b * 10) + '%')
                    .attr('data-band', b)
                    .attr('title', fmt_hz(FREQ[b]) +
                          ' -- glisser: gain, Maj+glisser: Q, double-clic: 0 dB')
                    .appendTo(holder);
            }

            /* drag a column: vertical for the gain, with Shift for the Q */
            holder.on('mousedown', '.eq10-col', function (ev) {
                var col = $(this);
                var ii = parseInt(col.parent().attr('data-in'), 10) - 1;
                var bb = parseInt(col.attr('data-band'), 10);
                var y0 = ev.pageY;
                var g0 = s.g[ii][bb], q0 = s.q[ii][bb];
                var shift = ev.shiftKey;
                s.touched[ii] = bb;
                ev.preventDefault();
                ev.stopPropagation();

                var move = function (e2) {
                    var dy = y0 - e2.pageY;
                    if (shift || e2.shiftKey)
                        set_q(icon, s, ii, bb, q0 + dy * 0.05);
                    else
                        set_gain(icon, s, ii, bb, g0 + dy * (GMAX - GMIN) / GRAPH_H);
                };
                var up = function () {
                    $(document).off('mousemove', move).off('mouseup', up);
                };
                $(document).on('mousemove', move).on('mouseup', up);
            });

            holder.on('dblclick', '.eq10-col', function (ev) {
                var col = $(this);
                var ii = parseInt(col.parent().attr('data-in'), 10) - 1;
                var bb = parseInt(col.attr('data-band'), 10);
                ev.preventDefault(); ev.stopPropagation();
                set_gain(icon, s, ii, bb, 0);
            });
        }

        /* factory lists: one per input, and each applies to its own input */
        icon.find('.eq10-preset').each(function () {
            var e = $(this);
            var ii = parseInt(e.attr('data-in'), 10) - 1;
            /* fill the labels from the table so the page and presets.ttl
               can never drift apart */
            e.find('option').each(function (k) {
                if (k > 0) $(this).text(FACT_NAME[k - 1].toUpperCase());
            });
            e.on('mousedown click', function (ev) { ev.stopPropagation(); });
            e.on('change', function () {
                var n = parseInt(e.val(), 10);
                if (n >= 0) apply_factory(icon, s, ii, n);
            });
        });

        icon.find('.eq10-insbtn').on('click', function (ev) {
            ev.preventDefault(); ev.stopPropagation();
            put(icon, s, 'input', parseInt($(this).attr('data-sel'), 10));
            paint(icon, s);
        });

        icon.find('.eq10-link').on('click', function (ev) {
            ev.preventDefault(); ev.stopPropagation();
            put(icon, s, 'link', s.link > 0.5 ? 0 : 1);
            paint(icon, s);
        });

        icon.find('.eq10-store').on('click', function (ev) {
            ev.preventDefault(); ev.stopPropagation();
            s.armed = !s.armed;
            paint(icon, s);
        });

        icon.find('.eq10-mem').on('click', function (ev) {
            ev.preventDefault(); ev.stopPropagation();
            var slot = parseInt($(this).attr('data-mem'), 10);
            if (s.armed) store_into(icon, s, slot);
            else         recall(icon, s, slot);
        });

        /* volume: click or drag along the strip */
        var vol = icon.find('.eq10-vol');
        var vol_from = function (pageX) {
            var o = vol.offset(), w = vol.width();
            var t = clamp((pageX - o.left) / w, 0, 1);
            put(icon, s, 'volume', round1(VMIN + t * (VMAX - VMIN)));
            paint(icon, s);
        };
        vol.on('mousedown', function (ev) {
            ev.preventDefault(); ev.stopPropagation();
            vol_from(ev.pageX);
            var move = function (e2) { vol_from(e2.pageX); };
            var up = function () {
                $(document).off('mousemove', move).off('mouseup', up);
            };
            $(document).on('mousemove', move).on('mouseup', up);
        });
    }

    /* ------------------------------------------------------- the switch -- */

    switch (event.type) {

    case 'start':
        var icon = event.icon;
        var s = st(icon);
        if (event.ports) {
            for (var k = 0; k < event.ports.length; ++k)
                take(s, event.ports[k].symbol, event.ports[k].value);
        }
        build(icon, s);
        paint(icon, s);
        break;

    case 'change':
        var s2 = st(event.icon);
        if (take(s2, event.symbol, event.value)) paint(event.icon, s2);
        break;
    }

    /* Fold one port value into the cache. Returns true when the picture
       has to be redrawn. Declared last on purpose: hoisting makes it
       available to the switch above. */
    function take(s, sym, val) {
        var m = /^gain(2?)_(\d+)$/.exec(sym);
        if (m) { s.g[m[1] ? 1 : 0][+m[2] - 1] = val; return true; }
        m = /^q(2?)_(\d+)$/.exec(sym);
        if (m) { s.q[m[1] ? 1 : 0][+m[2] - 1] = val; return true; }
        switch (sym) {
        case 'volume': s.vol   = val; return true;
        case 'input':  s.input = Math.round(val); return true;
        case 'link':   s.link  = val; return true;
        case 'preset': s.mem   = Math.round(val); return true;
        case 'cur_band':
            /* the Dwarf's navigation ring: 0..9 are the bands, 10 and up
               are its own pages, which have no column to highlight */
            s.sel = (val >= 0 && val < N_BANDS) ? Math.round(val) : -1;
            return true;
        }
        return false;
    }
}

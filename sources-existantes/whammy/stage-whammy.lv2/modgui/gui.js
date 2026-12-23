/* Stage Whammy - web icon script, BUILD9.
 *
 * Deliberately limited to DISPLAY. Measured on this machine: mod-ui
 * copies the icon after building it, and every event handler our script
 * attaches dies with the copy - so nothing here listens for a click.
 * Every interactive control in icon.html is a real mod-ui widget, which
 * mod-ui rebinds itself after each copy.
 *
 * What does work from here is the other direction: a monitored output
 * arrives as a 'change' event, and 'start' hands us the initial values
 * in event.ports. That is exactly what the bend meter needs.
 */
function (event, funcs) {
    'use strict';

    function paint(icon, v) {
        if (v > 1) v = 1;
        if (v < -1) v = -1;

        var fill   = icon.find('[data-x-fill]');
        var needle = icon.find('[data-x-needle]');
        var read   = icon.find('[data-x-read]');
        if (!fill.length) return;

        var half = Math.abs(v) * 50;          /* percent of the half track */

        if (v >= 0) {
            fill.removeClass('down');
            fill.css({ left: '50%', width: half + '%' });
        } else {
            fill.addClass('down');
            fill.css({ left: (50 - half) + '%', width: half + '%' });
        }
        needle.css({ left: (50 + v * 50) + '%' });
        read.text((v >= 0 ? '+' : '') + v.toFixed(2));
    }

    if (event.type === 'start') {
        var v = 0;
        var ports = event.ports || [];
        for (var i = 0; i < ports.length; ++i) {
            if (ports[i].symbol === 'position') v = ports[i].value;
        }
        event.data.last = v;
        paint(event.icon, v);
        return;
    }

    if (event.type === 'change') {
        if (event.symbol !== 'position') return;
        var nv = event.value;
        /* the meter is the only moving part; skip repaints that would
           not move a pixel */
        if (event.data.last !== undefined && Math.abs(nv - event.data.last) < 0.004) return;
        event.data.last = nv;
        paint(event.icon, nv);
    }
}

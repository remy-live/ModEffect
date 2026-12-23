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
    if (event.type === 'start') {
        var ports = event.ports || [];
        for (var i = 0; i < ports.length; i++) paint(event.icon, ports[i].symbol, ports[i].value);
    } else if (event.type === 'change') {
        paint(event.icon, event.symbol, event.value);
    }
}

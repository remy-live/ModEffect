function (event, funcs) {
    /* TRIO BUILD33 - ecran vivant.
       mod-ui recopie l'icone : on ne garde AUCUNE reference DOM d'un evenement
       a l'autre, on la recherche dans event.icon a chaque fois. Le script ne
       pose aucun ecouteur de clic (ils seraient perdus) : il ne fait qu'afficher. */

    var SONS = ["KICK", "KICK AC", "STOMP", "SNARE", "RIM", "SIDESTK", "SLAP", "TAMBOUR", "TAMB 2", "MARACA", "HAT", "HATLOFI", "COWBELL", "CRASH", "CLAP", "DOIGTS"];
    var FAMILLE = ["kick", "kick", "kick", "snare", "wood", "wood", "wood", "skin", "skin", "skin", "metal", "metal", "metal", "cym", "snare", "snare"];
    var CLES = ["kick", "kick_ac", "stomp", "snare", "rim", "sidestick", "cajon_slap", "tambour", "tambour2", "maraca", "hat", "hat_lofi", "cowbell", "crash", "clap", "doigts"];
    var MODES = ["PERCU", "SEQUENCEUR", "RYTHMES", "FAVORIS"];
    var STYLES = ["ROCK", "BALLADE", "BOSSA", "FUNK", "VALSE", "CAJON", "POP", "HARD ROCK",
                  "SLOW ROCK", "SHUFFLE", "DISCO", "REGGAE", "SAMBA", "MARCHE", "COUNTRY", "FOLK",
                  "SKA", "TWIST", "BOLERO", "RUMBA", "CHA CHA", "TANGO", "BLUES SHUFFLE", "BOOM BAP"];
    var NOTES = ["DO", "DO#", "RE", "MIB", "MI", "FA", "FA#", "SOL", "LAB", "LA", "SIB", "SI"];
    var QUAL = [["", "m", "7", "dim"], ["maj7", "m7", "7", "dim7"], ["maj9", "m9", "9", "dim9"],
                ["sus4", "sus4", "7sus4", "sus4"]];
    /* bornes des potentiometres, pour l'arc de valeur */
    var RANGE = { tempo: [40, 200], sig_num: [2, 12], bars: [1, 8], metro_level: [0, 1],
                  master: [0, 2], acc_hold: [1, 4] };

    var d = event.data;
    if (!d.v) {
        d.v = { g_mode: 0, g_state: 0, g_step: -1, g_bar: 0, g_geom: 16 | (4 << 6) | (2 << 9),
                g_inst: 0, g_inst_r: 3, g_sel: -1, g_bpm: 100, g_chord: -1, g_hits: 0, g_sync: 0,
                mode: 0, sig_num: 4, sig_den: 4 };
        for (var k = 0; k < 6; k++) { d.v["g_lane" + k] = -1; d.v["g_lane" + k + "a"] = 0; d.v["g_lane" + k + "b"] = 0; }
        d.hl = 0; d.hr = 0; d.pending = false; d.live = false; d.t0 = Date.now();
    }

    function take(sym, val) {
        if (sym === "g_hits") {
            var nl = val & 255, nr = (val >> 8) & 255, ol = d.v.g_hits & 255, or_ = (d.v.g_hits >> 8) & 255;
            if (nl !== ol) d.hl = Date.now();
            if (nr !== or_) d.hr = Date.now();
        }
        d.v[sym] = val;
    }

    if (event.type === "start") {
        var ps = event.ports || [];
        for (var i = 0; i < ps.length; i++) d.v[ps[i].symbol] = ps[i].value;
    } else if (event.type === "change" && event.symbol) {
        if (event.symbol.indexOf("g_") === 0) {
            d.live = true; d.lastOut = Date.now();          /* le DSP parle bien a l'ecran */
            if (event.value === -2) return;                 /* battement : rien a redessiner */
        }
        take(event.symbol, event.value);
    }

    var icon = event.icon;
    if (!icon || !icon.find) return;

    function q(sel) { return icon.find(sel); }

    function arcs() {
        q(".trio-knob").each(function () {
            var s = this.getAttribute("data-sym"), r = RANGE[s];
            if (!r || d.v[s] === undefined) return;
            var x = (d.v[s] - r[0]) / (r[1] - r[0]);
            if (x < 0) x = 0; if (x > 1) x = 1;
            var a = this.querySelector(".trio-arc");
            if (a) a.style.setProperty("--v", x.toFixed(3));
        });
    }

    /* le son suivant du cycle, en sautant ceux qu'on a coupes */
    function nextOn(from) {
        for (var i = 1; i <= SONS.length; i++) {
            var n = (from + i) % SONS.length;
            var m = d.v["mute_" + CLES[n]];
            if (!(m > 0.5)) return n;
        }
        return from;
    }

    function chordName(c) {
        if (c < 0) return "";
        var root = c % 12, qq = Math.floor(c / 12) % 4, col = Math.floor(c / 48) % 4;
        return NOTES[root] + QUAL[col][qq];
    }

    function draw() {
        var v = d.v, now = Date.now();
        var mode = v.g_mode | 0, st = v.g_state | 0, running = st & 1, sub = (st >> 1) & 3;
        var tempoSet = (st >> 3) & 1, learn = (st >> 4) & 3;
        var geom = v.g_geom | 0, spbar = geom & 63, spb = (geom >> 6) & 7, bars = (geom >> 9) & 15;
        if (spbar < 1) spbar = 16; if (spb < 1) spb = 4; if (bars < 1) bars = 1;
        var step = v.g_step | 0, bar = v.g_bar | 0;
        var root = q(".trio-pedal");
        if (!root.length) root = icon;

        root.removeClass("trio-m0 trio-m1 trio-m2 trio-m3 trio-showpads trio-showgrid")
            .addClass("trio-m" + mode).addClass(mode === 0 ? "trio-showpads" : "trio-showgrid");

        /* ligne d'etat */
        q(".trio-badge").text(MODES[mode]);
        var etat;
        var loopR = (st >> 7) & 1, stage = (st >> 6) & 1;
        /* RYTHMES et FAVORIS : memes gestes, des styles d'un cote, des cases de l'autre */
        var fav = mode === 3, loopF = (st >> 9) & 1, armed = (st >> 8) & 1;
        function fname(i) { return "FAV " + ((i | 0) + 1); }
        var sty = fav ? fname(v.g_fav) : (STYLES[v.g_style | 0] || "");
        var sa = fav ? fname(v.g_fav_a) : (STYLES[v.g_style_a | 0] || "");
        var sb = fav ? fname(v.g_fav_b) : (STYLES[v.g_style_b | 0] || "");
        var curA = fav ? v.g_fav === v.g_fav_a : v.g_style === v.g_style_a;
        var curB = fav ? v.g_fav === v.g_fav_b : v.g_style === v.g_style_b;
        var player = mode === 2 || mode === 3;
        var usedMask = v.g_fav_used | 0;
        if (mode === 0) {
            etat = sub === 3 ? "CHOIX DES SONS" : (sub === 1 ? "PAIRE" : "FRAPPE LIBRE");
            if (running) etat += " \u00b7 SUR " + (loopR ? (STYLES[v.g_style | 0] || "") : loopF ? fname(v.g_fav) : "LE SEQUENCEUR");
        }
        else if (fav && !usedMask) etat = "AUCUN FAVORI";
        else if (player && sub === 3) etat = (fav ? "CHOIX FAV " + (stage ? "B" : "A") : "CHOIX STYLE " + (stage + 1)) + " : " + sty;
        else if (player && sub === 1) etat = "PAIRE \u00b7 " + (running ? "JOUE " + sty : "A OU B POUR LANCER");
        else if (player) etat = (running ? "EN JEU \u00b7 " : "PRET \u00b7 ") + sty;
        else if (sub === 2 && armed) etat = "SAUVER DANS " + fname(v.g_fav_sel) + " ?";
        else if (sub === 2) etat = running ? "TRANSPORT · EN JEU" : "TRANSPORT · ARRET";
        else if (running) etat = mode === 1 ? "EN JEU · ENREGISTRE" : "EN JEU";
        else if (mode === 1) etat = learn === 1 ? "2E COUP = TEMPO" : (tempoSet ? "PRET" : "TAPE LE TEMPO");
        else etat = "PRET";
        q(".trio-state").text(etat).toggleClass("trio-live", !!running);
        var want = Math.round(v.mode);
        q(".trio-pend").text(d.live && want !== mode && want >= 0 && want <= 3 ? "→ " + MODES[want] : "");
        /* Aucune sortie recue : l'ecran ne montrerait que des valeurs de depart.
           Cas typique : le moteur audio tourne encore l'ancien binaire. */
        var mute = d.live ? (now - d.lastOut > 4000) : (now - d.t0 > 3500);
        root.toggleClass("trio-nolink", mute);
        q(".trio-nolinkmsg").text(mute ? "LE PLUGIN NE PARLE PAS A L'ECRAN \u2014 REDEMARRER MOD-UI (BUILD " + "33)" : "");
        /* la signature JOUEE : celle du favori en mode 4, 4/4 en rythmes */
        var num = Math.round(spbar / spb), den = spb === 2 ? 8 : 4;
        var sy = v.g_sync | 0;   /* BUILD35 : 0 seul, 1 horloge MIDI, 2 rampe CV */
        q(".trio-meter").html(num + "/" + den + " &middot; <em>" + Math.round(v.g_bpm) + "</em> BPM" + (sy > 0 ? " &middot; SYNC" : ""));
        q(".trio-syncv").text(sy === 2 ? "CV" : (sy === 1 ? "MIDI" : "SEUL"));
        q(".trio-syncst").toggleClass("trio-sync-on", sy > 0);

        /* PERCU : deux pads */
        if (mode === 0) {
            var sel = v.g_sel | 0;
            var nl = sub === 3 && sel >= 0 ? SONS[sel] : SONS[v.g_inst | 0];
            var nr = sub === 1 ? SONS[v.g_inst_r | 0] : (sub === 3 ? "VALIDER" : "\u2192 " + SONS[nextOn(v.g_inst | 0)]);
            q(".trio-pad-l .trio-padh").text(sub === 3 ? "CHOIX DU SON" : "SONNE A L'APPUI");
            q(".trio-pad-r .trio-padh").text(sub === 3 ? "" : (sub === 1 ? "SECOND SON" : "TENIR : CHOIX DES SONS"));
            q(".trio-pad-l .trio-padn").text(nl || "");
            q(".trio-pad-r .trio-padn").text(nr || "");
            q(".trio-pad-l .trio-padk").text(sub === 3 ? "GAUCHE · BALAYER" : "GAUCHE");
            q(".trio-pad-r .trio-padk").text(sub === 3 ? "DROITE" : (sub === 1 ? "DROITE" : "DROITE · SON +1"));
            q(".trio-pad-l").toggleClass("trio-flash", now - d.hl < 140).toggleClass("trio-pick", sub === 3);
            q(".trio-pad-r").toggleClass("trio-flash", now - d.hr < 140 && sub !== 3);
        }

        /* grille : pistes de la mesure affichee */
        if (mode !== 0) {
            var cols = Math.min(spbar, 48), any = false;
            for (var k = 0; k < 6; k++) {
                var lane = q(".trio-lane" + k), id = v["g_lane" + k] | 0;
                if (id < 0 || id >= SONS.length) { lane.addClass("trio-off"); continue; }
                lane.removeClass("trio-off").toggleClass("trio-cur", mode === 1 && k === 0);
                lane.find(".trio-lname").text(SONS[id]);
                var a = v["g_lane" + k + "a"] >>> 0, b = v["g_lane" + k + "b"] >>> 0;
                var cells = lane.find(".trio-cells");
                var el = cells.get(0);
                if (!el) continue;
                if (el.childNodes.length !== cols) {
                    var h = "";
                    for (var c = 0; c < cols; c++) h += '<i class="trio-c"></i>';
                    el.innerHTML = h;
                    el.style.gridTemplateColumns = "repeat(" + cols + ", 1fr)";
                }
                el.className = "trio-cells trio-f-" + FAMILLE[id];
                for (var c2 = 0; c2 < cols; c2++) {
                    var on = c2 < 24 ? (a >>> c2) & 1 : (b >>> (c2 - 24)) & 1;
                    if (on) any = true;
                    var cls = "trio-c";
                    if (c2 === 0) cls += " trio-bar1"; else if (c2 % spb === 0) cls += " trio-beat";
                    if (on) cls += " trio-on";
                    if (running && c2 === step) cls += " trio-ph";
                    if (el.childNodes[c2].className !== cls) el.childNodes[c2].className = cls;
                }
            }
            q(".trio-lanes").toggleClass("trio-hint", (mode === 1 && !any && !running) || (fav && !usedMask));
            q(".trio-empty").text(fav ? "SEQUENCEUR > TRANSPORT > DROITE DEUX FOIS"
                                 : tempoSet ? "FRAPPE A GAUCHE : LA BOUCLE PART" : "DEUX FRAPPES A GAUCHE OU TAP A DROITE");
        }

        /* mesures et accord */
        var bh = '<span>MES</span>';
        var nb = mode === 2 ? 1 : bars;
        for (var m = 0; m < nb; m++) bh += '<i class="' + (running && m === bar ? "trio-now" : "") + '"></i>';
        if (player && sub === 1) bh = '<span class="trio-ab' + (curA ? ' trio-abon' : '') + '">A ' + sa + '</span>'
                                    + '<span class="trio-ab' + (curB ? ' trio-abon' : '') + '">B ' + sb + '</span>';
        else if (mode === 2) bh = '<span>STYLE ' + sty + '</span>';
        else if (fav && usedMask) {
            bh = '<span>' + sty + '</span>';
            for (var m2 = 0; m2 < bars; m2++) bh += '<i class="' + (running && m2 === bar ? "trio-now" : "") + '"></i>';
        }
        if (mode === 0) bh = "";
        q(".trio-bars").html(bh);
        var cn = chordName(v.g_chord | 0);
        q(".trio-chord").html(cn ? "<small>ACCORD</small>" + cn : "");

        /* temps : vert le 1, rouge les autres, comme les diodes du Dwarf */
        var beats = Math.max(1, Math.min(12, Math.round(spbar / spb)));
        var cur = running && step >= 0 ? Math.floor(step / spb) : -1;
        var hot = running && step >= 0 && (step % spb) < Math.max(1, spb / 2);
        var bb = "";
        for (var t = 0; t < beats; t++)
            bb += '<i class="' + (t === cur && hot ? (t === 0 ? "trio-g" : "trio-r") : "") + '"></i>';
        q(".trio-beats").html(mode === 0 && !running ? "" : bb).toggleClass("trio-few", beats <= 8);

        /* ce que font les pieds, selon le mode */
        var L = "FRAPPE", R = "SON +1", LH = "", RH = "TENIR : CHOIX DES SONS";
        if (mode === 0) {
            if (sub === 3) { L = "BALAYER"; R = "VALIDER"; RH = ""; }
            else if (sub === 1) { L = SONS[v.g_inst | 0]; R = SONS[v.g_inst_r | 0]; RH = "TENIR : RETOUR"; }
            else L = SONS[v.g_inst | 0];
        } else if (mode === 1) {
            if (sub === 2) { L = running ? "STOP" : "PLAY"; R = armed ? "CONFIRMER" : "SAUVER " + fname(v.g_fav_sel);
                             LH = running ? "" : "TENIR : TOUT EFFACER"; RH = "TENIR : EDITION"; }
            else if (!running) { L = learn === 1 ? "2E COUP" : (tempoSet ? "1ER COUP" : "FRAPPE"); R = "TAP"; LH = ""; RH = ""; }
            else { L = "POSER " + SONS[v.g_inst | 0]; R = "SON +1"; LH = "TENIR : ANNULER"; RH = "TENIR : TRANSPORT"; }
        } else {
            if (sub === 3) { L = "BALAYER"; R = "VALIDER " + (fav ? (stage ? "B" : "A") : (stage + 1)); LH = sty; RH = "TENIR : ANNULER"; }
            else if (sub === 1) { L = "A \u00b7 " + sa; R = "B \u00b7 " + sb; LH = ""; RH = "TENIR : MODE INITIAL"; }
            else { L = running ? "STOP" : "START"; R = running ? (fav ? "FAV SUIVANT" : "STYLE +1") : "TAP"; LH = "";
                   RH = running ? (fav ? "TENIR : PAIRE DE FAVORIS" : "TENIR : PAIRE DE STYLES") : "TAP = TEMPO + DEPART"; }
        }
        q(".trio-fs-l .trio-fsname").text(L); q(".trio-fs-r .trio-fsname").text(R);
        q(".trio-fs-l .trio-fshold").text(LH); q(".trio-fs-r .trio-fshold").text(RH);
        q(".trio-fs-l").toggleClass("trio-flash", now - d.hl < 140);
        q(".trio-fs-r").toggleClass("trio-flash", now - d.hr < 140);

        /* les huit cases : pleines, vides, celle qui joue */
        var geo = v.g_fav_geom | 0;
        for (var f = 0; f < 8; f++) {
            var o = q(".trio-fopt" + (f + 1));
            var full = (usedMask >> f) & 1;
            o.toggleClass("trio-fempty", !full)
             .toggleClass("trio-fplay", !!(full && (fav || loopF) && running && (v.g_fav | 0) === f));
            o.find(".trio-fgeo").text(!full ? "VIDE" : ((v.g_fav_sel | 0) === f && geo ? (geo & 15) + "/" + ((geo >> 4) & 15) + " x" + (geo >> 8) : "\u25cf"));
        }

        arcs();
    }

    draw();
    /* une minuterie unique redessine avec la DERNIERE icone connue : le temoin
       doit pouvoir apparaitre meme quand plus aucun evenement n'arrive */
    d.redraw = draw;
    if (!d.timer) d.timer = setInterval(function () { try { d.redraw(); } catch (e) {} }, 1000);

    /* l'eclair d'un appui doit s'eteindre meme si plus rien ne change */
    if (event.type === "change" && event.symbol === "g_hits") {
        setTimeout(function () { draw(); }, 160);
    }
}

# ModEffect — les effets de Rémy pour le MOD Dwarf

Reconstruction des sources perdues, plugin par plugin, contre les binaires installés.

| Dossier | Contenu |
|---|---|
| `installes-2026-12-23` | Les plugins tels qu'installés sur le Dwarf le 23/12/2026 : les références. |
| `sources-existantes` | Les dernières sources retrouvées des autres plugins (plus anciennes que l'installé). |
| `mfx` | MFX et MFX Acoustic (même code) : reconstruits de B57 / B12 vers B77 / B32 (livrés B80 / B35, plus aucun écart connu au banc). |
| `voice` | Voice Screen : reconstruit de B9 vers B21 (livré B22). |
| `trio` | TRIO ECRAN : reconstruit de B38 vers B47 (livré B49, qui garde en plus la paire de sons). |
| `finisher` | Finisher : reconstruit de B10 vers B14 (B16, identique au B14 au banc). `make sub` : **Finisher Sub**, le même source sans les pieds, pour une sous-page. |
| `eq10s` | EQ10S : reconstruit de B27 vers B34 (B36, identique au B34 au banc). `make sub` : **EQ10 Sub**, le même source sans les pieds, pour une sous-page. |
| `whammy` | Stage Whammy : reconstruit de B13 vers B20 (livré B21 : le B20 au banc, plus un « 0 » qui s'affichait « 1 »). |
| `tuner-ecran` | TUNER ECRAN : reconstruit de B7 vers B17 (livré B18, identique au B17 au banc ; cœur déduit au banc, pas relu en entier). |
| `balance` | **Balance** (neuf, B1) : une page de niveaux pour une sous-page — guitare, voix, mix, et l'écart voix − guitare. Sans footswitch. |
| `antilarsen` | **Anti-Larsen** (neuf, B1) : deux voies, des coupes étroites qui se posent seules sur un larsen. Sans footswitch. |

Tuner duo (aucune source, installé B6) n'est pas reconstruit : Rémy a dit de ne pas le faire (24/12/2026).

**Les plugins « sous-page »** (EQ10 Sub, Finisher Sub, Balance, Anti-Larsen) ne demandent aucun footswitch : sur le Dwarf les
deux pieds appartiennent à la page, l'écran et les trois encodeurs à la sous-page. Un encodeur n'y fait que tourner :
le 1 choisit, le 2 règle, le 3 fait l'action (SAVE, RESET, CLEAR) ou le réglage le plus courant. Pas encore vérifié sur
la machine : qu'un écran dessiné en sous-page 2 ou 3 se montre et se cache bien.

 Chaque dossier a son `NOTES.md` : ce qui a été lu dans le
binaire, ce qui a été vérifié au banc et comment, ce qui n'est pas propre. Aucune de ces
reconstructions n'a été essayée sur le Dwarf : le banc compare au binaire installé, sous qemu.

Le Stage Looper est dans `remy-live/moddwarf`.

## mfx — état au 23/12/2026

`mfx/sources` contient les sources reconstruites de **MFX Screen** et **MFX Acoustic Screen**
(un seul code, deux bundles), écrites contre les binaires installés B77 et B32.

    cd mfx/sources
    make            # les deux bundles (aarch64), vérifiés : ports, ABI, étiquette de build
    make check      # descripteurs contre le code
    make test       # tests unitaires (dessin, liste d'affichage, miroir web, accordeur)
    make archives   # mfx-screen.tar.gz et mfx-acoustic-screen.tar.gz

| Dossier | Contenu |
|---|---|
| `mfx/sources/src` | Le code. `mfx.c` (le plugin), `mfx-stage.h` (les pages), `mfx-screen.h` (envoi de l'image), `remy-ui.h` (formes + liste d'affichage), `web-mirror.h` (écran sur la page web), `mc6-feedback.h`, `tuner_*`. |
| `mfx/sources/mfx-screen.lv2`, `mfx-acoustic-screen.lv2` | Descripteurs et interfaces web **des builds installés** (ils font foi) ; le `.so` y est compilé. |
| `mfx/sources/tools` | `check_ports.py`, `check_abi.sh`, `make_icons.py` (+ `icons/`), `unifdef.py`. |
| `mfx/sources/test` | Tests unitaires. |
| `mfx/sources/ancien-b57` | Ce qui restait du B57 et ne sert plus (ancien Makefile, générateurs, bancs). |
| `mfx/bench` | Banc différentiel : `dbench.c` fait tourner un `.so` aarch64 sous qemu avec un scénario ; `scr.sh` / `scrA.sh` comparent au B77 / B32 le son, les deux écrans pixel par pixel, les messages au Dwarf, le MIDI, l'état enregistré, la liste envoyée à la page web. |
| `mfx/re` | Outils de lecture du binaire de référence. |
| `mfx/NOTES.md` | Le journal : ce qui est identique, ce qui ne l'est pas, ce qui est déduit sans être compris. |

## voice — état au 23/12/2026

`voice/sources` contient les sources reconstruites de **Voice Screen** (mono et stéréo, un seul bundle),
écrites contre le binaire installé B21.

    cd voice/sources
    make            # le bundle (aarch64), vérifié : ports, en-têtes partagés, ABI, étiquette de build
    make check      # descripteurs contre le code
    make test       # tests unitaires (le cadre des pages)
    make archive    # voice-screen.tar.gz

| Dossier | Contenu |
|---|---|
| `voice/sources/src` | Le code. `voice.c` (le plugin : tranche, effets, programmes, favoris, gestes), `programs.h` (les sons), `voice-screen.h` (les deux pages et l'envoi de l'image), `stage-kit.h` (le cadre commun des pages), `remy-ui.h`, `stage-fonts.h`, `mc6-feedback.h` (les mêmes fichiers que MFX). |
| `voice/sources/voice-screen.lv2` | Descripteurs, préréglages et interface web **du build installé** (ils font foi) ; le `.so` y est compilé. |
| `voice/sources/tools` | `check_ports.py`, `check_shared.sh`, `check_abi.sh`. |
| `voice/sources/test` | Tests unitaires. |
| `voice/sources/ancien-b9` | Ce qui restait du B9 et ne sert plus (générateur de bundle, ancienne police, ancien banc, descripteurs de Voice sans écran). |
| `voice/bench` | Banc différentiel contre le B21 : `one.sh` (un scénario), `all.sh` (tout), `disk.sh` (fichier des favoris), `state.sh` (état du pedalboard), `gen_*.py` (les scénarios), `gen_fz.py` (sessions aléatoires). |
| `voice/re` | Outils de lecture du binaire de référence. |
| `voice/NOTES.md` | Le journal : ce que le B21 avait de plus, ce qui est vérifié, ce qui est reproduit sans être compris. |

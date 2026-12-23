# ModEffect — les effets de Rémy pour le MOD Dwarf

Reconstruction des sources perdues, plugin par plugin, contre les binaires installés.

| Dossier | Contenu |
|---|---|
| `installes-2026-12-23` | Les plugins tels qu'installés sur le Dwarf le 23/12/2026 : les références. |
| `sources-existantes` | Les dernières sources retrouvées des autres plugins (plus anciennes que l'installé). |
| `mfx` | MFX et MFX Acoustic (même code) : en cours de reconstruction, de B57 / B12 vers B77 / B32. |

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

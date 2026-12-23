# TUNER ECRAN : journal de reconstruction (B7 → B17) — COMMENCÉ, rien de reconstruit encore

Sources de départ : `sources-existantes/tuner-ecran` (TUNER ECRAN BUILD7, 21 ports). Référence : le bundle
installé, `TUNERECRAN_BUILD17_AARCH64_20261123` (`installes-2026-12-23/dwarf-tuner-screen.lv2`, 40 ports).
Travail dans `/home/claude/tunr` (work = sources B7 pour l'instant, bench = banc, re = lecture du binaire).

## Ce qui est en place (24/12/2026)

- Le banc tourne (`bench/one.sh`, `bench/gen_gal.py` : deux galeries de 41 images, écran plein `screen`
  et bandeau `strip`), les outils de lecture pointent sur le B17 (`re/ref.txt`).
- Comparaison des fonctions, B7 recompilé contre B17 : 19 identiques sur 64 — le cœur de la détection
  (`poly_read`, `prefer_shorter`, `tuner_new`, `gesture_short`, les libellés texte) n'a pas bougé.

## Ce que le B17 a de plus que le B7 (vu, pas encore lu ni recodé)

- 19 ports ajoutés en fin de liste : `out2`, `enc_mute`, `enc_look`, `enc_mode`, `pn_show`, `pn1_0..15`.
- **Le son n'est pas le même dès le premier échantillon** sur le banc (deuxième sortie, passage du son) :
  à lire dans `run` (128 → 151 instructions) et `tuner_run` (3 925 → 3 984).
- **L'écran est refait à la charte commune** : bandeau du haut SOUND/MUTE | NEEDLE/ARROWS/STROBE/NUMBERS/
  NOTE | AUTO/STRING x/6 STRINGS ; pieds « IN 1 | HOLD:MODE », « HOLD:NEXT », « STRING » qui se remplit ;
  bandeaux encadrés MUTED, SOUND ON, STRING E, LOOK NEEDLE, MODE 6 STRINGS ; cinq présentations ; l'onglet
  du nom de page. `tsc_render` (1 789 → 1 588 instructions), `tsc_render_strip` (2 939 → 3 432),
  `tsc_tick`, `needle`, `hint_words` sont tous différents.
- Trois encodeurs (mute, présentation, mode).

## Reste à faire

Tout : le son, les encodeurs, les deux écrans (à écrire sur le kit commun, comme EQ10S), l'onglet, l'état,
les séances au hasard, Makefile/tests, livraison. Même ordre de grandeur que Finisher ou EQ10S.

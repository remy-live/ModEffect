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

## Lecture commencée du B17 (24/12/2026, après le Whammy) — rien de recodé

Correspondance des fonctions (la table du descripteur le dit, `fpair.py` se trompait sur `run`) :
`run` = `f_16a0` (1 076 instructions : il contient maintenant les encodeurs et le nom de la page),
`instantiate` = `f_2850`, `connect_port` = `f_10a4`, `widget_shown` = `f_1380`, `tuner_run` = `f_3f80`
(garde d'entrée `f_83f0`), `tuner_view` = `f_8570`, `tuner_is_muted` = `f_8490`, `tuner_note_midi` = `f_84c0`,
`tuner_set_ui` puis resynchronisation = `f_8254`, `tsc_tick` = `f_12b80`, `tsc_visible` = `f_12b60`,
écran plein = `f_bd00` (3 616), bandeau = `f_f580` (3 432).

Ce que `run` fait de plus que celui du B7 (lu jusqu'à l'instruction 680 sur 1 076, à vérifier au banc) :

- `TunerCtl` n'a pas changé de forme. `look`, `mode_sel` et `cut` ne sont plus recopiés des ports : `run`
  tient ses propres valeurs (`look_i`, `mode_i`, `cut_on`) et les donne au cœur.
- Premier passage : `look_i` et `mode_i` = les ports arrondis, `cut_on` = `cut` > 0,5 ; les valeurs des ports
  et des trois encodeurs sont mémorisées ; le cran des deux encodeurs tournants part de 1,0.
- Passages suivants, avant `tuner_run` : `tuner_view` puis `cut_on` = ce que le cœur dit (muet ou non) ;
  `mode_i` = 0 si AUTO, 1 si six cordes, sinon 2 + la corde visée ; puis, dans cet ordre, un port `look`,
  `mode` ou `cut` qui a **changé** l'emporte ; `enc_mute` qui change **inverse** `cut_on` ;
  `enc_look` et `enc_mode` : l'écart depuis la dernière valeur, ignoré au-delà de 0,3 (le port a sauté),
  le plus petit écart vu sert de cran (plancher 0,0015), n = écart / cran arrondi, de 1 à 4 ;
  `look_i` avance de n modulo 5, `mode_i` de n modulo 8.
- `tuner_run` a deux arguments audio de plus : (cœur, [8], [16], [24] ou NULL si non connecté, [32], n,
  ctl, cents, freq) — l'ordre exact in/out/in2/out2 est à lire dans `connect_port`.
- Après : `muted`, `note`, le nom de la page (16 ports → `scr + 0x8e0`, `fresh` à 1 quand il change),
  `pn_show`, puis `tsc_tick` pour l'écran plein (`+0x218`) et le bandeau (`+0xe38`), et l'écran texte
  coupé tant que l'écran plein est visible (comme au B7).

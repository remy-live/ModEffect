# EQ10S : journal de reconstruction (B27 → B34) — EN COURS

Sources de départ : `sources-existantes/eq10s` (EQ10S BUILD27, 60 ports, widget « curve »). Référence : le
bundle installé, `EQ10S_BUILD34_AARCH64_20261123` (`installes-2026-12-23/eq10s.lv2`, 79 ports). Travail dans
`/home/claude/eqr` (work = sources, bench = banc différentiel, re = lecture du binaire ; `re/ref.txt` dit quel
binaire les outils lisent). Même méthode que Finisher et TRIO.

## Ce que le B34 a de plus que le B27 (vu au descripteur, aux galeries et dans le binaire)

- 19 ports ajoutés en fin de liste : `fact_1`, `fact_2` (courbe d'usine par entrée, 0 = « - », 1..8),
  `pn_show`, `pn1_0..15` (nom de la page).
- Un second widget, `screen` (plein écran 128×64, « BUILD28 : tout l'affichage à la charte commune ») ;
  `curve` (124×37) reste pour les pedalboards qui l'ont déjà.
- Tous les textes en anglais (INPUT, WIDTH, VALUE, RENAME, CURSOR, LETTER, LINKED/SPLIT, NAMED, SAME, noms
  des courbes d'usine FLAT, AC GTR, ANTI-FB, PERC, VOICE, VOICELO, DYN MIC, CON MIC).
- LED : pied 1 toujours bleu (au lieu de vert/bleu selon l'entrée) ; pied 2 vert / rouge.
- Renommer : le curseur a deux positions de plus, OK (8) et CANCEL (9) (« TURN », « = OK », « = CANCEL »).
- Un mode « mémoires » (textes MEMS, EXIT, PREV, NEXT, GO, PLAYING, `MEM %d/%d`, MEMORIES, `%d  %s`) : champ
  d'état à l'offset 8884 (actif) et 8888 (mémoire parcourue). Entrée et gestes : pas encore lus.
- Quand le widget `screen` est affiché, les textes des pieds ne sont plus envoyés (il les dessine).

## Écran `screen` (galeries `gal_r`, `gal_f`, `gal_m` du B34)

Bandeau du haut trois cases (BAND n | GAIN | WIDTH ; VOLUME/PRESET/MEMORY/LINK | VALUE | RENAME), une ligne de
lecture en gros (31HZ +0.0 Q1.4), la ligne du 0 dB avec le curseur de bande (un cadre, rempli selon le gain),
les barres des dix bandes quand une courbe est chargée, pieds « IN 1 | EQ ON » ; appui long pied 1 : STORE qui
se remplit puis « MEM 1 SAVED » ; appui long pied 2 : CANCEL ; renommer : huit points, OK et CANCEL encadrés.

## Fait

- Banc en place (`bench/one.sh`, `gen_gal.py`, `sheet.py`), outils de lecture rendus indépendants du plugin
  (`re/refbin.py`).
- Sans widget, B27 et B34 : **même son** (`a1`), mêmes messages à quatre lignes près une fois les textes
  traduits (les LED ci-dessus).
- 11 fonctions identiques sur 43, la plupart des autres à l'identique de structure ; les grosses différences
  sont `run` (2 300 → 3 456 instructions), `refresh_hmi` (lu, à recoder), `readings`, `widget_shown`, et huit
  fonctions nouvelles (le dessin de `screen`).

## Reste à faire

LED et `refresh_hmi`, mode mémoires, renommer avec OK/CANCEL, `fact_1/2`, widget `screen`, nom de page,
les deux écarts du widget `curve` (`gal_c` : r10, r12), état, séances au hasard, Makefile/tests, livraison.

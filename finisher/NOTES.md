# Finisher : journal de reconstruction (B10 → B14) — EN COURS

Sources de départ : `sources-existantes/finisher` (Finisher BUILD10, 47 ports). Référence : le bundle
installé, `FINISHER_BUILD14_AARCH64_20261123` (`installes-2026-12-23/finisher.lv2`, 74 ports). Travail dans
`/home/claude/finr` (work = sources, bench = banc, re = lecture du binaire), même méthode que TRIO
(`trio/NOTES.md`).

## Acquis (23/12/2026)

- Le banc tourne : `bench/one.sh`, `bench/gen_a.py` (sans écran), `bench/gen_gal.py` (trois galeries de
  l'écran du B14).
- Sans toucher aux nouveaux ports, le B10 et le B14 donnent **le même son et les mêmes messages** (`a1` :
  les deux entrées nourries, cinq préréglages sur la voie 1, trois sur la voie 2, réglages, MATCH, BYPASS).
  Le traitement d'une voie (`chan_run`, 2 597 instructions) est le même code.
- Les 47 premiers ports n'ont pas changé. Les 27 ajoutés en fin de liste : `route` (SPLIT, CROSS, MIX,
  LINK, 1>BOTH, SERIES), `in1_gain`, `in2_gain`, `out1_gain`, `out2_gain`, `enc1`, `enc2`, `enc3`, `sw1`,
  `sw2`, `pn_show`, `pn1_0..15`.

## Ce que le B14 a de plus (vu, à recoder)

- **Le routage** et les quatre niveaux d'entrée et de sortie, dans `run` (3 495 → 6 013 instructions).
- **L'écran dessiné**, deux pages (lu dans le descripteur et vu sur les galeries) :
  - ROUTE : le schéma (IN1, IN2, voies A et B, OUT1, OUT2, un vu-mètre par prise, les fils du routage) ;
    encodeur 1 = le routage, encodeur 2 = la prise, encodeur 3 = son niveau.
  - TONE : la liste des 19 réglages d'une voie (LANE, PRSET, FAV, BASS … CEIL) avec jauge, MAGIC en
    quatrième ligne fixe ; encodeur 1 = la ligne, encodeur 2 = la valeur, encodeur 3 = MAGIC.
  - switch 1 = l'autre page, switch 2 = MATCH.
- **Tout en anglais** : EMPTY / OK / EDITED, STORED IN n, LANE, GUITAR, VOICE, les préréglages (GTR, VOX,
  PERC, WARM, LIVE, BBOX, CHOR…), les noms courts des réglages (TREBL, BRITE, LOCUT, MID F, ATTCK, BODYF,
  BODY-, DE-SS, OUT, CEIL).
- Nom de page (`pn_show`, `pn1_*`).

## Lu ou vu depuis (23/12, à recoder)

- Textes de l'écran texte passés à l'anglais dans le source (EMPTY / OK / EDITED, STORED IN n, LANE, FAV,
  GUITAR, VOICE, noms des préréglages) : `a1` identique. Les valeurs des préréglages n'ont pas changé.
- `a2` (NAV, ADJUST, STORE, puis sw1, sw2, enc1-3 sans écran dessiné) montre ce que le B14 fait de plus même
  sans son écran : la LED de `sw1` bleue et celle de `sw2` verte quand MATCH est en service, réaffirmées
  chaque seconde ; la LED de STORE **bleue** (et non jaune) quand le favori est modifié ; `sw2` demande à
  l'hôte de basculer le port `match` ; les trois encodeurs agissent (rangée FAV : port `fav` demandé, puis
  les 16 réglages réécrits…). Les pages ROUTE / TONE vivent donc dans `run`, pas dans l'écran.
- Dans `run` du B14 : `route` borné 0..5, niveaux d'entrée bornés −24..+12 dB et de sortie −30..+6 dB, chacun
  ne reprenant la main que quand son port bouge ; gain d'entrée glissé sur le bloc, crête mesurée (les
  vu-mètres) ; puis le routage après `chan_run` (SERIES : A puis B ; 1>BOTH ; CROSS ; MIX à 0,5 ?).
- L'écran : même famille que celui de TRIO B47 (mêmes fonctions de texte). Page TONE = la liste à trois
  lignes qui défilent et une quatrième fixe (MAGIC), comme Voice ; page ROUTE = un schéma dessiné.

## Reste à faire

Tout le reste : routage et niveaux (son), encodeurs et switches, textes, écran, nom de page, état, séances
au hasard, Makefile, tests, livraison.

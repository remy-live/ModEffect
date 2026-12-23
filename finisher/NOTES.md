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

## Reste à faire

Tout le reste : routage et niveaux (son), encodeurs et switches, textes, écran, nom de page, état, séances
au hasard, Makefile, tests, livraison.

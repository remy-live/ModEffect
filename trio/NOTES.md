# TRIO écran : journal de reconstruction (B38 → B47) — EN COURS

Sources de départ : `sources-existantes/trio/trio-ecran-BUILD38-sources`. Référence : le bundle installé,
`TRIOECRAN_BUILD47_AARCH64_20261123` (`installes-2026-12-23/trio-ecran.lv2`). Travail dans `/home/claude/trior`
(work = sources, bench = banc, re = lecture du binaire), même méthode que Voice (`voice/NOTES.md`).

## Acquis (23/12/2026)

- Ports : 170 → 187. Les 17 ajoutés, en fin de liste : `pn_show`, `pn1_0..15` (nom de page). Rien d'autre.
- Le kit de sons (perc_kit.h) est identique à l'octet ; seuls deux noms changent (TAMBOUR → TAMB, DOIGTS → FINGERS).
- Les deux switches de la page sont inversés : `sw1` = le switch qui choisit (comme `hit_r`), `sw2` = celui qui
  joue (comme `hit_l`).
- LED : gauche (hit_l, sw2) éteinte à l'arrêt, verte quand ça tourne, rouge quand ça tourne en SEQ ; droite
  (hit_r, sw1) bleue ; battement : vert (temps fort) / bleu.
- Textes en anglais (REGLAGE → SETTING, SON → SOUND, FRAPPE → HIT, TENIR= → HOLD=, PRET → READY…). La table
  complète se retrouve avec `bench/trmap.py` sur les sessions aléatoires.
- Avec ces retouches : `a1` (4 modes, appuis courts et longs, pads, sans écran) et `s1` (avec écran) donnent le
  même son, les mêmes messages aux mêmes instants et les mêmes sorties que le B47.

## Reste à faire

- Traductions restantes et écarts de comportement vus par les sessions aléatoires (`bench/fz.sh`) :
  sous-modes CHOIX / PAIRE (B47 : BROWSE, SELECT, NEXT, LOCK, LOCKED, « LET GO: %s », « %s? », UNDONE / REDONE).
- Écran entièrement redessiné dans le B47 (cadre de `stage-kit.h` : 3 cellules en haut, 2 pieds en bas ;
  dessin de l'instrument en mode PERCU ; liste des réglages « SET n/25 | VALUE | tempo ») : à recoder.
  Le pied gauche affiche le texte du switch droit et inversement ; « libellé valeur » si ça tient dans la
  cellule (61 / 62 px), sinon le libellé seul (lu dans le binaire, `f_16ef0`).
- Nom de page, cadence d'envoi, état, sessions aléatoires, Makefile, tests, livraison.

## Lu dans le B47 (23/12, à recoder)

- Pieds de l'écran (`f_16ef0`) : `sk_bottom(gauche = texte du switch droit, droite = texte du switch gauche)`.
- Switch droit (hit_r / sw1), dans `run` (`f_1a8d4` @2167-2204) : le temps d'appui est compté (`+13944`) et
  tout se décide AU RELÂCHEMENT : > 5 s rien ; ≥ 3 s changement de mode (@3332) ; ≥ 1,5 s l'action longue
  (@4146 : PAIR / CHOOSE / LOCK en PERCU, EDIT / TRANSP en SEQ, PAIR / STYLES / NONE en RHYTHMS et FAVS) ;
  sinon l'action courte. Le B38 déclenchait l'action longue à 1,5 s pendant la tenue.
  Pendant la tenue, l'écran annonce ce que fera le relâchement (`+13960` étape 1 « LET GO: x » avec
  remplissage `+13964`, étape 2 le nom du mode suivant, étape 3 « mode? »).
- Switch gauche : action longue à 1,5 s pendant la tenue, comme avant (@2126-2137 → @2589).
- Sous-modes de paire refaits : en PERCU, pendant le choix, les deux pieds disent NEXT (chacun fait défiler
  son son), tenir à droite = LOCK ; textes BROWSE, SELECT, LOCKED, UNDONE, REDONE, GO.

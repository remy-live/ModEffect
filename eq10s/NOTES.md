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

## Lu dans le binaire et recodé (24/12)

- **Pied 1** (`sw1_read`, fonction à part dans le B34) : relâché avant 600 ms = clic (entrée 1 ↔ 2) ;
  relâché entre 600 ms et 2 s, pendant que STORE se remplit = ranger dans la mémoire affichée ; tenu
  2 s = ouvrir les **mémoires**, tout de suite. Le remplissage est dessiné par seizièmes.
- **Mémoires au pied** : pied 1 clic = suivante, pression plus longue = précédente, tenu 2 s = sortir ;
  pied 2 clic = GO (la mémoire en main joue, port `preset` suivi), tenu = sortir. Fermeture seule après
  12 s. Les encodeurs ne sont pas bloqués.
- **Renommer** : le curseur va jusqu'à OK (8) et CANCEL (9) ; y tourner l'encodeur 3 valide ou annule.
- **`fact_1`, `fact_2`** : un bouton plus qu'un réglage — la courbe d'usine choisie est appliquée à cette
  entrée, puis le port revient à « - ».
- **LED** : pied 1 bleu (clignote dans les mémoires), pied 2 vert / rouge ; vert et rouge clignotants en
  renommage.
- **Textes des pieds** : non envoyés quand le widget `screen` est affiché (il les dessine).
- **Widget `curve`** : « > OK » / « > CANCEL » à droite et plus de lettre soulignée quand le curseur y est ;
  envoi « une image part entière ou attend » (≤ 1024 octets), comme TRIO.
- `widget_shown` : `curve` ou `screen` (plein écran), format de pixel vérifié.

## Vérifié au banc (B34 installé contre le source)

| quoi | résultat |
|---|---|
| `a1`, `a2` (sans widget : tous les gestes, mémoires, renommage, `fact_*`, réglages) | identiques (son, messages et leurs instants, sorties) |
| `gal_c`, `gal_c2` (widget `curve`, y compris les états nouveaux) | identiques (images, envois) |
| widget `screen` | **pas encore écrit** |

## Reste à faire

Le widget `screen` (le rendu est dans `run` à partir de l'instruction 1892, plus les fonctions f_35b0,
f_3740, f_3a00, f_2510, f_2630), l'onglet du nom de page (`pn_show`, `pn1_*` : la lecture des ports est
dans `run` 714-768, même mécanique que TRIO), état, séances au hasard, Makefile/tests, livraison.

Repères dans le binaire : ports à `s + 40 + 8·i` ; `in_sel` 8844, `link` 8848, `bypass` 8852, `pos` 8856,
`mem` 8860, `hold_stage` 8876, `hold_fill` 8880, `mems` 8884, `mems_idx` 8888, `mems_held` 8892,
`mems_until` 8896, `editing` 8904, `cursor` 8908, `edit_name` 8912, `flash` 8924, `flash_until` 8928 ;
`cw` à 1344 (`full` +8, `w` +12, `h` +14, image +32, `dev` +0x420, `virgin` +2080, `next_ms` +2088) ;
onglet : nom 5536, `show` 5556, `fresh` 5560 ; jetons 6984, `ms` 6976.


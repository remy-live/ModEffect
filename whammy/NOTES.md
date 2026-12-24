# Stage Whammy : journal de reconstruction (B13 → B20 retrouvé → BUILD21)

Les dernières sources retrouvées étaient celles du BUILD13 (23 ports, `sources-existantes/whammy`). Ce
dossier contient le source **retrouvé** du build installé sur le Dwarf le 23/12/2026,
`STAGE_WHAMMY_BUILD20_AARCH64_20261207` (44 ports, `installes-2026-12-23/stage-whammy.lv2`). Le BUILD21 est
ce source recompilé, avec **une** correction d'affichage (voir « Ce que le BUILD21 change »).

- `sources/` : `src/whammy.c` (le plugin : boutons, moteur Grain, écran texte, encodeurs de la page),
  `src/poly.h` (le second moteur), `src/whammy-screen.h` (la page dessinée) sur le kit commun
  (`remy-ui.h`, `stage-kit.h`, mêmes fichiers que TRIO), `Makefile`, `tools/`, `test/`.
- `bench/` : le banc différentiel (le B20 installé contre le source recompilé, sous qemu).
- `re/` : les outils de lecture du binaire.

## Ce que le B20 a de plus que le B13

- **21 ports ajoutés en fin de liste** : `scr_side`, `scr_go`, `scr_back` (les trois encodeurs de la page),
  `pn_show`, `pn1_0..15` (le nom de la page), `engine`.
- **La page dessinée** (widget `whammy`, plein écran) :
  - en haut `-1 OCT | ▲UP ou ▼DOWN | +1 OCT` ; au milieu les deux bends dessinés comme leur forme dans le
    temps (aller, tenue, retour) avec leurs deux temps, et entre eux la jauge du bend en cours (un repère
    à une octave quand le côté en a deux) ; en bas les deux pieds ▼ ▲, allumés pendant qu'ils tirent.
    Le côté en pointillé est celui que Wham Universal tire.
  - encodeur 1 : marche sur quatre champs (octave DOWN, temps DOWN, temps UP, octave UP) et **arme le côté**
    du champ ; encodeur 2 : le temps d'aller, ou bascule 1/2 octaves ; encodeur 3 : le temps de retour.
    Un cran de temps vaut 5 ms sous 300, 10 sous 1000, 25 au-dessus.
  - les trois encodeurs sont relatifs : après chaque geste le plugin demande à l'hôte de remettre le port au
    milieu (`control-input-port-change-request`), et ne relit pas sa propre demande comme un geste (0,4 s
    d'attente par port). Les temps et les octaves choisis à l'écran sont demandés à l'hôte de la même
    façon : ce sont les ports `rise_ms`, `fall_ms`, `rise_lo_ms`, `fall_lo_ms`, `range`, `range_lo`, donc
    **c'est le pedalboard qui les garde**. Le plugin ne range rien lui-même (pas d'état).
  - l'image : 25 par seconde au plus, bandes de 8 lignes réduites aux colonnes touchées, payées en jetons
    (6000 octets/s, seau de 1100). Règle du B20 : la bande impayée attend (les pages plus récentes disent
    « une image part entière ou attend ») ; laissée telle quelle, voir plus bas.
  - l'onglet du nom de la page (`pn_show`, `pn1_*`), une seconde.
- **Le second moteur, Poly** (`engine` = 1) : la ligne à retard raccordée de TONE3000 (`PitchShift.cpp`,
  licence MIT, `LICENSE-TONE3000.txt`), portée en C sans libm. Le moteur ne change que quand aucun bend
  n'est en cours.
- Le moteur Grain, les sept boutons, les sélecteurs, l'écran texte et ses LED : **inchangés depuis le B13**
  (le banc le dit : mêmes échantillons, mêmes messages).

## Comment c'est vérifié

`bench/one.sh script` joue le même script au B20 et au source recompilé et compare : le son (échantillon
par échantillon), chaque image aux instantanés, chaque bande d'image envoyée et son instant, chaque message
vers l'écran (LED, textes, barre, **demandes de port**) et son instant, la sortie `position` bloc par bloc.

Résultats du source **avant** la correction du BUILD21 (c'est lui qui est comparé au B20) :

| quoi | résultat |
|---|---|
| `a1` (sans page dessinée : tous les boutons, les deux moteurs, 1 049 600 échantillons) | identique |
| `a2` (sans page dessinée : les trois encodeurs, 1 238 messages dont les demandes de port) | identique |
| `gal_w` (galerie de la page : 60 images, les quatre champs, temps extrêmes, 2 octaves, onglet) | 60 identiques, 562 bandes identiques |
| 32 séances au hasard (`gen_fz.py` 0 à 31, 70 gestes ; écran absent, plein, 96×48 ou 128×40) | 32 identiques |
| `make check` (44 ports, en-têtes partagés, page web), `make test` (18 tests sous sanitizers) | OK |

Puis le BUILD21 livré (`make`, sans symboles) rejoué sur `a1`, `gal_w`, `fz13` : identique ; sur `fz4` et
`fz8` (les séances qui passent par deux temps à 0) : seules les lignes 43 à 47 des images diffèrent, c'est
la correction ci-dessous. `fz8` a été joué avec `CAPS=0` (ce que le Dwarf annonce).

**Rien de tout cela n'est un essai sur le Dwarf.** Le banc obéit tout de suite aux demandes de port ; sur la
machine elles reviennent plus tard — c'est le rôle des 0,4 s d'attente, qui sont transcrites du binaire mais
dont le banc ne peut pas dire si elles suffisent.

## Ce qui a été lu, et ce qui a été ajusté à l'image

Lu dans le binaire et transcrit : le moteur Poly en entier (`poly.h` ; deux expressions ont dû être écrites
dans la forme exacte de l'original pour retomber sur les mêmes bits), les trois encodeurs (champs, pas des
temps, bascule d'octave et ses 0,6 s, demandes de port et leur attente), ce que la page lit du plugin, la
forme des bends (partage des 38 colonnes entre aller et retour, de 8 à 30, la trame grise), les temps et
leur pastille (centrage, bornes, coins), la jauge (17 lignes par côté, arrondi), la cadence et les jetons.

**Ajusté à l'image, pas transcrit** : le cadre fixe (bandeau, filets, cadre de la jauge, repères, flèches
des pieds). Dans le binaire il est déroulé octet par octet ; je l'ai réécrit avec le kit commun
(`sk_top`, `sk_bottom`, `sk_name_tag`) et vérifié par les images. `widget_shown` (taille de zone, format
de pixel) est repris de Finisher sans lecture du B20 : les zones 128×64, 96×48 et 128×40 donnent les
mêmes images et les mêmes bandes, les autres tailles ne sont pas essayées.

## Ce que le BUILD21 change par rapport au B20

1. **Temps d'aller à 0 quand les deux temps sont à 0** : le B20 écrit « 1 » (un reste de garde contre la
   division par zéro), le BUILD21 écrit « 0 ». Le son n'est pas concerné.
2. **Port jamais connecté** : `instantiate` pointe tous les ports sur une case neutre. Un hôte les connecte
   toujours ; c'est l'ancien banc d'essai (23 ports) qui plantait sur les 21 nouveaux.
3. L'icône web dit `B21` (elle disait encore `B13`). Le descripteur `whammy.ttl` est celui du B20, intact.

## Vu, et laissé tel quel

- La règle d'envoi « la bande impayée attend » au lieu de « l'image entière ou rien ». Essayée : sur les
  15 séances rejouées avec la règle commune, les bandes envoyées sont les mêmes (la jauge fait deux octets
  de large, le seau n'est jamais à court). Je n'ai donc rien changé à ce qui tourne sur le Dwarf.
- Deux temps à quatre chiffres côte à côte : leurs pastilles se touchent (`2000 2000`). Lisible, pas beau.
- `tools/check_gui.py` interdisait `set_port_value` dans `gui.js` (règle du B13). Le B20 s'en sert pour
  écrire le nom de la page ; le contrôle autorise maintenant cette écriture-là, et elle seule.
- `test/mesures/` : les cinq programmes de mesure du B13 (`chord`, `cpu`, `crack`, `ripple`, `stuck`),
  gardés tels quels, pas dans `make test`.

# Finisher : journal de reconstruction (B14 retrouvé → BUILD15)

Le source du Finisher installé avait été perdu après le BUILD10 (47 ports). Ce dossier contient le source
**retrouvé** du build installé sur le Dwarf le 23/12/2026, `FINISHER_BUILD14_AARCH64_20261123` (74 ports,
`installes-2026-12-23/finisher.lv2`). Le BUILD15 est ce source recompilé : il ne change **rien** au B14
(aucun port, aucun son, aucune image) — il le rend seulement modifiable.

- `sources/` : `src/finisher.c` (son, commandes, textes), `src/fin-screen.h` (la page dessinée) sur le kit
  commun (`remy-ui.h`, `stage-kit.h`, mêmes fichiers que TRIO), `Makefile`, `tools/`, `test/`.
- `bench/` : le banc différentiel (le B14 installé contre le source recompilé, sous qemu).
- `re/` : les outils de lecture du binaire.

## Ce que fait le B14 (et donc le source)

- **Deux voies** A et B (le traitement d'une voie n'a pas changé depuis le B10 : même code).
- **Routage** (port `route`) : SPLIT, CROSS, MIX (somme, sans demi), LINK (une voie stéréo, réglages de A
  recopiés sur B ; ceux de B reviennent en quittant), 1>BOTH, SERIES (A puis B, latence 128 au lieu de 64).
- **Un niveau par prise** : entrées −24..+12 dB, sorties −30..+6 dB, glissés sur le bloc ; une jauge par
  prise (crête, retombée en 0,3 s).
- **La page du Dwarf**, deux écrans — pied 1 : l'autre écran (LED bleue) ; pied 2 : MATCH (LED verte) :
  - ROUTE : le schéma. Encodeur 1 = le routage, 2 = la prise, 3 = son niveau (un demi-dB par cran).
  - TONE : 19 lignes (LANE, PRSET, FAV, puis les 16 réglages), trois visibles, MAGIC toujours en bas.
    Encodeur 1 = la ligne, 2 = sa valeur, 3 = MAGIC.
  - L'image : 20 par seconde au plus, bandes de 8 lignes payées en jetons (6000 octets/s, seau de 1100),
    « une image part entière ou attend » ; l'onglet du nom de la page (`pn_show`, `pn1_*`), une seconde.
- NAV / ADJUST / STORE et leur écran texte (B10) sont toujours là pour qui les assigne.
- **État** : seuls les favoris sont rangés par le plugin (une propriété + `finisher-favs.bin`). Le routage,
  les niveaux, MATCH sont des ports : c'est le pedalboard qui les garde. Ce que chaque voie « porte »
  (l'étiquette `A PERC`, `B F2` du schéma) n'est pas gardé : au rallumage les boîtes disent `A`, `B`.

## Comment c'est vérifié

`bench/one.sh script` joue le même script au B14 et au source recompilé et compare : le son (échantillon par
échantillon), chaque image aux instantanés, chaque bande d'image envoyée et son instant, chaque message
vers l'écran (LED, textes, demandes de port) et son instant, les sorties de contrôle bloc par bloc.

| quoi | résultat |
|---|---|
| `a1`, `a2`, `r1` (sans page dessinée : son, six routages, niveaux, écran texte) | identiques |
| `gal_r`, `gal_t`, `gal_m` (galeries des deux écrans) | identiques |
| `gal_x` : l'écran ROUTE sur **tout** son domaine (6 routages × BYPASS × 4 prises, voies chargées, son) | 48 images identiques |
| 24 séances au hasard (`gen_fz.py` 20 à 43, 50 à 70 gestes, écran qui va et vient, nom de page, son) | 24 identiques |
| `state.sh` : ce que chacun range, et chacun relisant l'état de l'autre | identiques |
| `make check` (74 ports, en-têtes partagés), `make test` (89 vérifications sous sanitizers) | OK |
| le binaire livré (`make`, sans symboles) rejoué sur les galeries | identique |

**Rien de tout cela n'est un essai sur le Dwarf.** Le banc dit que le BUILD15 se comporte comme le B14
installé ; il ne dit rien de plus que ce que le B14 fait déjà sur la machine.

## Ce qui a été lu, et ce qui a été ajusté à l'image

Lu dans le binaire et transcrit : `run` (routage, niveaux, pieds, encodeurs, LED, demandes de port), la page
TONE entière, les textes et formats de valeurs, la jauge (0 à −48 dB, 9 lignes, toujours une allumée), la
cadence et les jetons de l'envoi, les tables de noms.

**Ajusté à l'image, pas transcrit** : les fils et le rond de somme de l'écran ROUTE. Dans le binaire ils sont
déroulés pixel par pixel (le compilateur a replié les tracés), il n'y a plus d'algorithme à lire. Je les ai
réécrits avec un tracé de droite ordinaire (`fs_wire`) et des extrémités choisies pour retomber sur les
mêmes pixels. Deux pixels du routage MIX (88,34 et 95,34) ne tombent sur aucune droite simple et sont posés
à la main. C'est un dessin fixe qui ne dépend que du routage : `gal_x` couvre tous ses cas, donc l'identité
est établie — mais si on redessine ces fils un jour, il n'y a pas de « règle d'origine » à respecter.

## Points pas propres, signalés

- `finisher.c` est un seul gros fichier (1 200 lignes, `run` très long), commentaires en français alors que
  TRIO/Voice/MFX sont en anglais. Fidèle à l'origine ; à découper le jour où on y touche.
- L'écran texte d'origine (NAV/ADJUST) et la page dessinée cohabitent : deux façons de régler la même chose.
- MFX n'est toujours pas sur `stage-kit.h` ; Finisher, TRIO et Voice le sont.
- Les anciens outils du B10 (`ancien/` : banc, fuzz, coût) ne tournent plus (47 ports) ; remplacés par
  `make test` et le banc.

## Installer (terminal du Mac)

    ssh root@192.168.51.1 'rm -rf /root/.lv2/finisher.lv2 && tar xzf - -C /root/.lv2 && systemctl restart mod-ui' < ~/Downloads/finisher.tar.gz

Inutile tant qu'on ne change rien : le BUILD15 fait ce que fait le B14 déjà installé.

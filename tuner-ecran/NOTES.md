# TUNER ECRAN : journal de reconstruction (B7 → B17 retrouvé → BUILD18)

Les dernières sources retrouvées étaient celles du BUILD7 (19 ports, `sources-existantes/tuner-ecran`). Ce
dossier contient le source **retrouvé** du build installé sur le Dwarf le 23/12/2026,
`TUNERECRAN_BUILD17_AARCH64_20261123` (40 ports, `installes-2026-12-23/dwarf-tuner-screen.lv2`). Le
BUILD18 est ce source recompilé : il fait au banc ce que fait le B17, sans correction de comportement.

- `sources/` : `dwarf-tuner.c` (l'enveloppe LV2 : ports, encodeurs de la page, nom de la page),
  `tuner_core.c` (le cœur : détection, gestes du pied, écran texte, LED), `tuner_screen.c` (les deux écrans
  dessinés), le kit commun (`remy-ui.h`, `stage-kit.h`, `stage-fonts.h`, ceux de TRIO), `Makefile`,
  `test_tuner.c`, `scrbench.c`, les contrôles. `sources/NOTES.md` est le LISEZMOI, avec en tête ce qui a
  changé depuis le BUILD7.
- `bench/` : le banc différentiel (le B17 installé contre le source recompilé, sous qemu).
- `re/` : les outils de lecture du binaire (`mdiff.py` : où deux fonctions divergent).

## Ce que le B17 a de plus que le B7

Lu dans le binaire pour l'enveloppe, déduit au banc pour le reste (voir plus bas) :

- **21 ports en fin de liste** : `out2`, `enc_mute`, `enc_look`, `enc_mode`, `pn_show`, `pn1_0..15`.
- **Le son** : IN 1 → Out, IN 2 → Second out, les deux coupés ensemble ; l'accordeur écoute la source
  choisie. (Au B7 la source choisie sortait sur Out.) Une sortie Out non connectée n'est plus écrite.
- **Les trois encodeurs de la page** : `run` tient lui-même le look, le mode et la coupure et les donne au
  cœur. À chaque bloc il reprend le mode et la coupure tels que le cœur les a (le pied les change aussi) ;
  un port `look`, `mode` ou `cut` qui **change** l'emporte ; `enc_mute` qui change **inverse** la coupure ;
  un cran d'`enc_look` ou d'`enc_mode` avance ou recule d'un pas dans la liste, qui boucle (5 looks, 8
  modes). Un saut de plus de 0,3 de la course n'est pas une main : ignoré. Le binaire calcule aussi une
  taille de cran apprise (plancher 0,0015) dont il ne garde que le signe ; je ne l'ai pas recopiée.
- **Écran texte** : un look qui change est nommé (« L ARROWS », « L NEEDLE », « L STROBE », « L NUMBER »,
  « L NOTE ») — pas celui du chargement ; pendant qu'un changement est nommé, les afficheurs des deux
  encodeurs le montrent aussi.
- **LED** : son coupé = rouge, coupé et juste = vert, sondes = bleu. Plus de blanc ni de jaune.
- **La page entière**, refaite sur la charte : trois cases en haut (SOUND/MUTE allumé quand coupé, le
  look, le mode), deux en bas (l'entrée, et HOLD:MODE / HOLD:NEXT remplacé, pied tenu, par ce que le
  relâchement fera : STRING x, STRING, 6 STR, AUTO, NOTHING, allumé) ; au milieu les cinq looks — ce sont
  ceux du bandeau du B7, agrandis ; la rangée des six cordes en corde à corde ; les six barres sur une
  ligne pointillée en six cordes ; un changement nommé dans un cadre (MUTED, SOUND ON, LOOK x, STRING x,
  MODE AUTO, MODE 6 STRINGS, MODE LATCH), sauf pied tenu ; son coupé : un mur de chaque côté ; sondes : une
  page PROBE ; l'onglet du nom de la page.
- **Le bandeau** : plus de « AUTO », plus de bannière de build ; MUTE prend la place du repère de corde
  quand il n'y a pas la place dessous (hauteur ≤ 38, donc sur les 37 lignes du Dwarf).
- **Envoi** : l'image part entière ou attend (elle partait bande par bande au B7).

## Comment c'est vérifié

`bench/one.sh script` joue le même script au B17 et au source recompilé et compare le son des deux sorties
(échantillon par échantillon), les quatre sorties de contrôle bloc par bloc (cents, fréquence, muet,
note), chaque message de l'écran texte et son instant, chaque image aux instantanés, chaque bande d'image
envoyée et son instant.

| quoi | résultat |
|---|---|
| `a1`, `a2`, `a3` (sans écran dessiné : pied, potards, encodeurs, LED ; `CAPS=255`) | identiques |
| galeries de la page : `gal_s`, `gal_l` (5 looks × 3 modes × 7 notes), `gal_p` (six cordes), `gal_x` (sondes, pied tenu, coupure, encodeurs), `gal_q` (dièses), `gal_q96` (zone 96×48) | identiques |
| les mêmes galeries pour le bandeau 124×37 : `gal_h`, `gal_lh`, `gal_ph`, `gal_xh`, `gal_qh` | identiques |
| 32 séances au hasard (`gen_fz.py` 0 à 31, 70 gestes ; sans écran, page 128×64 ou 96×48, bandeau 124×37 ou 128×64) | 32 identiques |
| `a1`, `fz8`, `fz13` rejoués avec `CAPS=0` | identiques |
| en tout | 49 scripts sur 49, 2 385 images |
| `make check` (40 ports), `make gui`, `make test` (`test_tuner` + `scrbench` 93 contrôles, sous sanitizers), `make abi` | OK |

**Rien de tout cela n'est un essai sur le Dwarf.**

## Ce qui a été lu, et ce qui ne l'a pas été

**Lu et transcrit** : `run` (encodeurs, nom de la page, ordre des appels), `connect_port`, `instantiate`,
`widget_shown` ; dans la page, la formule des barres des six cordes et la règle « rangée pleine ».

**Déduit au banc, pas lu** : tout le reste. Le cœur du B17 (`tuner_run`, 3 984 instructions) n'a pas été
relu ligne à ligne : j'ai cherché ce qui différait du B7 par les messages et les sorties, trouvé trois
choses (le look nommé, les afficheurs pendant un changement, les LED), et constaté qu'après elles le son,
les quatre sorties et tous les messages sont identiques sur les 49 scripts. La page entière (3 616
instructions) est réécrite à partir du code du bandeau du B7 et du kit, et ajustée image par image. Une
différence du B17 qu'aucun de mes scripts ne provoque m'a donc échappé si elle existe.

**Non reproduit ou non vu** :
- Le bandeau à des hauteurs que le Dwarf ne donne pas : 34 lignes, et 30 lignes ou moins, diffèrent du
  B17 (31 à 33 et 35 à 64 sont identiques). Je n'ai pas cherché la règle.
- « - - - » (rien entendu) : sa place est vérifiée en AUTO pour les cinq looks sauf NUMBERS ; en corde à
  corde et pour NUMBERS elle est **supposée** (le banc n'a jamais produit ces cas : il y a toujours un peu
  de guitare dans l'entrée).
- `gui.js`, `settings.html` et le descripteur sont ceux du B17, non relus.

## Vu, et laissé tel quel

- **« L STROBE », « L NEEDLE », « L ARROWS », « L NUMBER » font huit caractères** et partent sur le nom du
  footswitch, qui en tient sept. C'est ce que fait le B17. `test_tuner` les compte au lieu d'échouer. À
  décider : les raccourcir.
- L'icône web disait encore `B12` ; elle dit `B18`. Le reste du modgui et le descripteur sont intacts.
- `check_gui.py` compte maintenant les classes de `settings.html` ; `check_ports.py` déplie `pn1_0..15`.

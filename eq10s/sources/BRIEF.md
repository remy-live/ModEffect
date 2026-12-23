# EQ10S — dossier de reprise (EQ10 avec écran)

Rémy DEVODDERE · novembre 2026 · MOD Dwarf (aarch64)

Ce dossier contient tout ce qu'il faut pour reprendre le travail sur EQ10 sans
rien savoir de ce qui a précédé. Le looper est dans un dossier séparé, exprès.

## Ce qu'est EQ10

Un égaliseur dix bandes pour MOD Dwarf, piloté aux encodeurs. Une molette
parcourt les bandes, une deuxième règle le gain, une troisième la largeur (Q).
Huit mémoires, deux entrées avec une courbe chacune, un volume de sortie,
un lien qui garde les deux entrées identiques.

État au moment du gel : **BUILD27**, 60 ports, navigation SW 1/SW 2/ENC 1-3, 69 ports à indices continus, binaire
aarch64 `libc` seule et GLIBC_2.17, les quatre TTL valides.

## Ce qui vient d'être ajouté : le widget courbe

Depuis Starless 19 un plugin peut **dessiner des pixels** sur l'écran du Dwarf.
EQ10 déclare un widget `curve` sur trois colonnes (124 × 37) qui affiche la
vraie réponse de la chaîne.

Le code du dessin est entièrement dans `eq10s.lv2/curve-widget.h`, inclus depuis
`plugin.c` après les helpers mathématiques. Il n'ajoute aucune bibliothèque :
pas de libm, comme le reste du plugin.

Ce qu'il dessine :

- la courbe exacte du cascade, calculée depuis les coefficients que l'audio
  fait tourner au même instant — produit des |H(w)|² sur les bandes actives,
  un seul logarithme par colonne
- axe horizontal logarithmique, dix octaves depuis 20 Hz
- un repère sur chacune des dix bandes, posé sur la courbe ; anneau avec un
  point au centre pour la bande en cours d'édition, petite croix pour les
  autres
- un ombrage en damier (un pixel sur quatre) entre la courbe et le 0 dB
- la ligne du 0 dB clairsemée, un pixel sur quatre, pour qu'une bande à plat
  ne se confonde pas avec elle
- une ligne de lecture en bas : `4KHZ +7.5 W1.4`

## BUILD27 (2026-11-06) — la pédale se déplace

Rémy : tout fonctionne mais la pédale ne se déplace pas dans la pedalboard.
Cause : la poignée `mod-drag-handle` était posée SOUS la façade (z-index 1
contre 2) qui couvre toute la pédale — aucun clic ne l'atteignait — et il lui
manquait `mod-role="drag-handle"`. Corrigé : poignée limitée au bandeau du
haut (58 px, sans aucune commande), AU-DESSUS de la façade (z-index 3),
curseur « move ». Vérifié au navigateur : le haut tombe sur la poignée, le
graphe, les listes et le volume restent cliquables. Témoin « B27 » dans le
sous-titre de la pédale (cache du navigateur : Cmd+Maj+R). Le binaire ne
change que par sa marque. L'ancien EQ10 a probablement le même défaut.

## BUILD26 (2026-11-04) — le plugin prend toute la machine

Principe posé par Rémy, valable pour tout plugin de ce genre : on assigne
**deux footswitchs et trois encodeurs** une fois pour toutes, les ports
portent le nom du MATÉRIEL (SW 1, SW 2, ENC 1-3) et la navigation est
construite dans le plugin. Le widget couvre les trois colonnes d'encodeurs :
il porte toutes les lectures, et le plugin n'envoie aucun texte aux
encodeurs tant que le widget est affiché.

| | sur une bande | sur une page |
|---|---|---|
| ENC 1 | l'anneau : 10 bandes, VOLUME, PRESET, MEMOIRE, LINK (boucle) | idem |
| ENC 2 | gain (0,1 dB, ×5 en tour rapide) | la valeur de la page |
| ENC 3 | Q (0,1, ×5 en tour rapide) | MEMOIRE : renommer |
| SW 1 | court : entrée 1 ↔ 2 · long (600 ms) : ranger dans la mémoire affichée | |
| SW 2 | court : EQ on/off · long : CANCEL (courbes d'avant l'entrée sur PRESET/MEMOIRE) | |

Renommer (page MEMOIRE, tourner ENC 3) : ENC 2 déplace le curseur, ENC 3
choisit la lettre (espace, A-Z, 0-9, - .), SW 1 valide, SW 2 annule. Huit
caractères, affichés en double taille. Un nom vide s'affiche « MEM n ».

Ports : liste refaite à neuf (URI neuve, aucune pedalboard ne la tenait),
60 ports contigus — 0-3 audio, 4 sw1, 5 sw2, 6-8 enc1-3, 9 bypass, 10 volume,
11 input, 12 link, 13 preset (mémoire, pour la page web), 14 store (page web),
15-54 gain_n / q_n / gain2_n / q2_n, 55-59 sorties cur_band, cur_gain, cur_q,
w_state, w_sends. Les symboles utilisés par le modgui, presets.ttl et
monitoredOutputs sont tous conservés. Désormais la liste est GELÉE : ajouts
à la fin seulement.

LES ENCODEURS SONT DES ENTIERS 0-10000 (défaut 5000). Trouvé au banc : un
port continu 0-1 n'a que 200 crans de course, et un bouton partagé par toutes
les bandes et pages arrive en butée au cours d'une séance (le volume s'est
bloqué à −1,6 au lieu de −3,5). Si le firmware avance un port entier d'une
unité par cran, c'est 5000 crans de chaque côté. La taille du cran est prise
dans addressed() (étendue / (steps − 1)) ou apprise comme le plus petit saut —
donc ça marche aussi si le firmware avance de 50. À VÉRIFIER SUR LA MACHINE.

Mémoires : fichier `/data/remy/eq10s-memories.bin` (hors du bundle : une
réinstallation efface le bundle, et donc tout ce qui est dedans — l'ancien
emplacement perdait les mémoires à chaque build). Version 4 du format
(courbes + noms). Les mémoires partent aussi dans l'état de la pedalboard ;
au rechargement, le fichier gagne s'il existe (il est plus récent).

Banc : `tools/test_eq10s.c` (inclut plugin.c, faux hôte qui accepte les
demandes de port, faux HMI à 10001 pas, faux widget, worker synchrone) —
`make bench`. Les anciens bancs (bench.c, cwtest, cwpage) visaient
l'ancienne liste de ports et ont été retirés.

## Nom : EQ10S, à côté de l'ancien EQ10 (2026-11-04)

Demandé par Rémy pour ne pas écraser l'EQ10 sans écran déjà installé. Tout ce
qui identifie le plugin a changé : bundle `eq10s.lv2`, binaire `eq10s.so`,
descripteur `eq10s.ttl`, URI `http://moddevices.com/plugins/remy/eq10s`
(dans les TTL ET en dur dans plugin.c), préréglages `…/eq10s#…`, nom
« EQ10 Screen », label « EQ10S », fichier de mémoires `eq10s-curves.bin`
(dans son propre bundle, donc mémoires séparées), marque
`BUILD_TAG=EQ10S_BUILD25_AARCH64_20261104`. Les fichiers du modgui gardent
leurs noms, sans conséquence. Une pedalboard qui contient l'ancien EQ10 le
garde ; EQ10S s'ajoute comme un nouveau plugin, ports identiques.

## BUILD25 — l'écran refait (maquette A, choisie par Rémy le 2026-11-03)

L'ancien dessin (courbe en escalier, damier, croix sur chaque bande, police
3×5) a été jugé moche. Cinq maquettes au pixel près ont été faites ; Rémy a
choisi la **A · Trait net** :

- une ligne d'en-tête en police **5×7** (le widget possède ses pixels, il n'est
  pas tenu à la Terminal3x5 du firmware) : à gauche la bande, au milieu le
  gain, à droite le Q — `4KHZ  +7.5  Q1.4`
- la courbe : un trait d'un pixel, sans ombrage ; une pente raide est
  partagée moitié-moitié entre deux colonnes pour ne pas faire d'escalier
- 0 dB en pointillés (un pixel sur trois)
- bande en cours : colonne pointillée + point rond sur la courbe ; les autres :
  un repère de deux pixels sur le bord du bas
- sur une PAGE, la courbe reste et l'en-tête dit la page et sa valeur
  (`VOLUME  -3.5DB`, `PRESET  CANCEL`, `MEMOIRE LOAD MEM 3*`, `LINK  SEPARE`,
  `ENTREE  IN 1`) — c'est ainsi qu'est traitée la question de navigation
- bypass : en-tête `OFF` au milieu, plus de courbe

Corrigé au passage : un gain ou un volume entre −0,9 et −0,1 s'affichait
avec un « + » (`%+d` de t/10 donne « +0 »). Helper `fmt_tenths()`.

Livraison remise aux règles : marque `BUILD_TAG=EQ10_BUILD25_AARCH64_20261103`,
binaire strippé, une seule archive aarch64 (plus d'armhf), sources hors du
bundle. Nouveau banc `tools/cwpage.c` (inclut plugin.c, gare l'anneau sur
chaque page et écrit les images dans /tmp/cwtest/).

À savoir : après un changement, le widget peut mettre jusqu'à ~0,5 s à
repeindre, quand les textes obligatoires ont mis le seau à jetons dans le
négatif (plancher −10, recharge 20/s).

## Les pièges déjà payés — ne pas les repayer

**Le seau à jetons.** C'est le bug qui a donné un écran vierge en BUILD22. Une
trame complète coûte 592 octets, soit 2,3 jetons, et le seau n'en contient que
4 pendant que les libellés et les barres y puisent. Il n'y avait jamais assez
de jetons libres, donc **aucun** envoi ne partait, sans la moindre erreur.
Deux règles en vigueur depuis :

- la première trame d'un affichage est **obligatoire** et passe quoi qu'il
  arrive — tant qu'elle n'est pas arrivée, la zone est noire
- ensuite le widget **paie à la ligne** : s'il ne peut pas s'offrir le
  rectangle entier, il envoie les lignes qu'il peut et laisse le reste sale
  pour la période suivante

**Le banc d'essai doit accorder la fonction HMI.** Sans elle le plugin
n'envoie aucun texte, le seau reste plein et le bug ci-dessus est invisible.
`tools/cwtest.c` branche un faux HMI qui adresse les six encodeurs comme le
ferait l'utilisateur.

**Deux sorties de diagnostic** existent pour ne plus deviner, visibles dans la
page web du plugin :

| W STATE | ce que ça veut dire |
|---|---|
| 0 | l'hôte n'a pas accordé la fonction de dessin |
| 1 | accordée, mais aucun widget affiché |
| 2 | widget affiché, aucun pixel encore parti |
| 3 | des pixels sont partis |

`W SENDS` compte les bitmaps envoyés.

**Les règles de la machine**, valables pour tout plugin Dwarf :

- plancher ABI GLIBC_2.17, `libc` seule, jamais libm
- tout nouveau port s'ajoute **à la fin**, un indice ne change jamais de sens
- la marque de version doit être `__attribute__((used)) static const volatile`,
  sinon `-O2` la supprime ; et il faut la chercher dans le `.so`, pas dans les
  sources
- un descripteur qui ne déclare pas `hmi:PluginNotification` ne reçoit jamais
  `addressed()`, donc aucun affichage ne peut partir, quel que soit le code

## Mesuré hors machine

| | |
|---|---|
| premier affichage (repeint tout) | 1 envoi, 592 octets |
| rien ne bouge | 0 envoi |
| une bande qui bouge | ~316 octets, un rectangle partiel |
| après `widget_hidden` | 0 envoi |
| balayage continu | ~46 octets par image |

## Construire

```sh
# natif, pour le banc (avec les détecteurs mémoire)
gcc -std=gnu99 -O1 -g -Wall -fsanitize=address,undefined \
    -I<lv2-includes> -Ieq10s.lv2 \
    -o /tmp/cwtest tools/cwtest.c eq10s.lv2/plugin.c -lm && /tmp/cwtest

# pour le Dwarf (zig donne le plancher GLIBC sans chaîne croisée)
zig cc -target aarch64-linux-gnu.2.17 -std=c99 -O2 -fPIC \
   -fvisibility=hidden -ffast-math -fno-math-errno -shared \
   -I<lv2-includes> -o eq10s.lv2/eq10s.so eq10s.lv2/plugin.c
```

Puis vérifier : `readelf -d` ne doit montrer que `libc.so.6`, et
`readelf -sW --dyn-syms | grep UND` aucune version au-dessus de GLIBC_2.17.

## Installer sur la machine

Retirer le bloc de la pedalboard **avant** d'installer, le reposer après —
sinon un bloc plus ancien que les nouveaux ports garde des ports non branchés
et le plugin retombe sur ses constantes internes. Et toujours
`COPYFILE_DISABLE=1` devant un `tar` fait depuis un Mac, sinon des fichiers
`._*` atterrissent dans `/root/.lv2` et lilv les prend pour des bundles.

## Ce qui reste ouvert

- la navigation : la molette BAND parcourt les dix bandes **plus** cinq pages
  (Input, Volume, Preset, Memory, Link), et le widget affiche une courbe vide
  quand on est sur une de ces pages. À trancher : les retirer de l'anneau, ou
  les rendre accessibles autrement.
- l'hôte ne limite pas encore le trafic des widgets (Andrea le dit dans ses
  points ouverts) ; en attendant, le budget partagé décrit plus haut est tenu
  par le plugin lui-même.

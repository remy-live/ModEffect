# EQ10S : journal de reconstruction (B34 retrouvé → BUILD35)

Sources de départ : `sources-existantes/eq10s` (EQ10S BUILD27, 60 ports, widget « curve »). Référence : le
bundle installé, `EQ10S_BUILD34_AARCH64_20261123` (`installes-2026-12-23/eq10s.lv2`, 79 ports).
Le BUILD35 est le source retrouvé du B34, recompilé : il ne change **rien** au B34 (aucun port, aucun son,
aucune image, aucun message) — il le rend seulement modifiable.

- `sources/` : le projet tel qu'il était (Makefile, `eq10s.lv2/plugin.c`, `curve-widget.h`, `tools/`),
  plus `eq10s.lv2/eq-screen.h` (l'écran plein, écrit sur le kit commun `remy-ui.h` / `stage-kit.h`,
  mêmes fichiers que TRIO et Finisher) et `tools/check_ttl.py`.
- `bench/` : le banc différentiel (B34 installé contre le source, sous qemu). `re/` : lecture du binaire
  (`re/ref.txt` dit quel binaire les outils lisent).

## Ce que le B34 a de plus que le B27 (vu au descripteur, aux galeries et dans le binaire)

- 19 ports ajoutés en fin de liste : `fact_1`, `fact_2` (courbe d'usine par entrée, 0 = « - », 1..8),
  `pn_show`, `pn1_0..15` (nom de la page).
- Un second widget, `screen` (plein écran 128×64, « BUILD28 : tout l'affichage à la charte commune ») ;
  `curve` (124×37) reste pour les pedalboards qui l'ont déjà.
- Tous les textes en anglais (INPUT, WIDTH, VALUE, RENAME, CURSOR, LETTER, LINKED/SPLIT, NAMED, SAME, noms
  des courbes d'usine FLAT, AC GTR, ANTI-FB, PERC, VOICE, VOICELO, DYN MIC, CON MIC).
- LED : pied 1 toujours bleu (au lieu de vert/bleu selon l'entrée) ; pied 2 vert / rouge.
- Renommer : le curseur a deux positions de plus, OK (8) et CANCEL (9) (« TURN », « = OK », « = CANCEL »).
- Un mode « mémoires » au pied (MEMS, PREV, NEXT, GO, PLAYING, `MEM n/8`, MEMORIES) :
  détail plus bas.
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

## L'écran plein (`screen`), écrit sur le kit commun

Lu dans le binaire : il est dessiné dans le tampon du widget `curve` et part par le même `cw_flush` (un
rectangle englobant, « entier ou attend ») ; l'onglet du nom de page a la mécanique de TRIO (une seconde,
les lignes recouvertes mises de côté et remises) ; les trois lectures en gros sont coupées à la largeur
de leur case (42 px).

**Pas transcrit instruction par instruction** : le rendu du B34 est déroulé dans `run` (environ 1 500
instructions de pixels). Je l'ai réécrit avec le kit commun (`sk_top`, `sk_bottom`, `sk_hold_fill`,
`sk_name_tag`, police `RU_FB`) en reprenant la géométrie sur les images du B34, puis vérifié au pixel
près sur les galeries et les séances au hasard ci-dessous. Le B34 avait son propre code de dessin
(antérieur au kit) ; à l'écran c'est la même chose, dans le source c'est le kit. Un compteur de
diagnostic du B34 (nombre de textes coupés, dernier texte coupé) n'est pas repris : rien ne le lit.

Si la zone donnée par l'hôte est plus petite que 128×64, le B34 a des cas particuliers que je n'ai pas
reproduits (le Dwarf donne toujours 128×64 à un widget plein écran ; le banc aussi).

## Vérifié au banc (B34 installé contre le source)

| quoi | résultat |
|---|---|
| `a1`, `a2` (sans widget : tous les gestes, mémoires, renommage, `fact_*`, réglages) | identiques (son, messages et leurs instants, sorties, fichier des mémoires) |
| `gal_c`, `gal_c2` (widget `curve`, y compris les états nouveaux) | identiques (images, envois) |
| `gal_r`, `gal_f`, `gal_m`, `gal_s` (écran plein : 91 images) | identiques (images, envois) |
| 28 séances au hasard (`gen_fz.py` 0 à 27, 60 à 70 gestes ; écran plein, `curve` ou sans widget selon la graine) | 28 identiques, avec le binaire livré |
| `state.sh` : l'état rangé, le fichier des mémoires, chacun relisant l'état de l'autre | identiques |
| `make check` (ABI, 4 fichiers Turtle, 79 ports dans l'ordre du source), `make bench` (75 vérifications sous sanitizers) | OK |

Trouvé par les séances au hasard (et corrigé, lu dans le binaire) : le bouton `store` de la page web
revient tout seul à 0 après avoir rangé ; une lecture trop longue (« ANTI-FB* ») est coupée à sa case.

**Rien de tout cela n'est un essai sur le Dwarf.**

## Points pas propres, signalés

- Le banc partageait le fichier `/data/remy/eq10s-memories.bin` entre les deux versions comparées (sur
  ma machine `/data` existe) : `one.sh` repart maintenant sans fichier pour chacune et garde le sien.
  Les tests natifs (`make bench`) n'écrivent plus dans `/data` (`EQ_DATA_DIR`, à la compilation).
- Les sources sont restées dans le dossier du bundle (`eq10s.lv2/plugin.c`), comme dans le projet
  d'origine ; `make dist` ne met dans l'archive que le binaire, les `.ttl` et le modgui.
- `plugin.c` garde l'en-tête historique BUILD26 ; le résumé du B34 est ajouté au-dessus.

## Installer (terminal du Mac)

    ssh root@192.168.51.1 'rm -rf /root/.lv2/eq10s.lv2 && tar xzf - -C /root/.lv2 && systemctl restart mod-ui' < ~/Downloads/eq10s-aarch64.tar.gz

Inutile tant qu'on ne change rien : le BUILD35 fait ce que fait le B34 déjà installé. Les mémoires sont
dans `/data/remy/`, hors du bundle : elles survivent à l'installation.

Repères dans le binaire : ports à `s + 40 + 8·i` ; `in_sel` 8844, `link` 8848, `bypass` 8852, `pos` 8856,
`mem` 8860, `hold_stage` 8876, `hold_fill` 8880, `mems` 8884, `mems_idx` 8888, `mems_held` 8892,
`mems_until` 8896, `editing` 8904, `cursor` 8908, `edit_name` 8912, `flash` 8924, `flash_until` 8928 ;
`cw` à 1344 (`full` +8, `w` +12, `h` +14, image +32, `dev` +0x420, `virgin` +2080, `next_ms` +2088) ;
onglet : nom 5536, `show` 5556, `fresh` 5560 ; jetons 6984, `ms` 6976.


## BUILD36 (24/12/2026) : EQ10 SUB, l'édition pour une sous-page

Demande de Rémy : l'égaliseur ne doit plus prendre une page entière du Dwarf. Sur le Dwarf les deux
footswitchs appartiennent à la page et l'écran avec ses trois encodeurs à la sous-page ; un plugin qui se
passe des pieds peut donc vivre en sous-page 2 ou 3 de la page d'un autre.

- **Un seul source, deux éditions.** `plugin.c` se compile avec `EQ_FEET` 1 (EQ10S, inchangé) ou 0
  (`make sub` → `build/eq10sub.lv2`, `eq10sub.tar.gz` : URI `…/remy/eq10sub`, étiquette EQ10SUB). Le
  descripteur et la page web d'EQ10 SUB sont **fabriqués** par le Makefile à partir de ceux d'EQ10S
  (mêmes 79 ports, mêmes symboles) ; rien n'est recopié à la main.
- **Ce que faisaient les pieds devient trois arrêts de plus sur l'anneau de l'encodeur 1** : INPUT
  (encodeur 2 : IN 1 / IN 2), EQ (encodeur 2 : OFF à gauche, ON à droite), STORE (encodeur 2 choisit la
  mémoire sans rien charger, **tourner l'encodeur 3 écrit** — la même convention que OK et CANCEL du
  renommage). Sur PRESET, l'encodeur 3 est UNDO (ce que faisait l'appui long du switch 2).
  Passer sur un arrêt n'écrit jamais rien.
- **L'écran** : la bande des deux switches laisse la place à une ligne d'état — l'entrée réglée, la
  mémoire qui joue (étoilée si la courbe s'en est écartée), EQ ON ou EQ OFF (allumé quand c'est OFF).
- **Les ports des switches restent** dans le descripteur et répondent encore si on les assigne.
- **Mémoires** : EQ10 SUB a son propre fichier (`/data/remy/eq10sub-memories.bin`). Au premier démarrage,
  s'il n'existe pas, il lit celles d'EQ10S comme point de départ et n'écrit jamais dans leur fichier.

Vérifié : EQ10S recompilé reste identique au B34 au banc différentiel (a1, gal_c, gal_m, gal_s, fz0, fz5,
fz11) ; `make bench` passe `test_eq10s` (75 contrôles) et `test_eq10sub` (31 contrôles, sous sanitizers).
Avec `EQ_SHOTS=dossier`, `test_eq10sub` laisse ses écrans en `.pbm`.

**Pas vérifié** : rien sur le Dwarf. En particulier qu'un écran dessiné placé en sous-page 2 ou 3 reçoit
bien « affiché / caché » au changement de sous-page — tout le principe en dépend. La liste des mémoires
au pied (appui très long du switch 1) n'a pas d'équivalent aux encodeurs dans EQ10 SUB : les mémoires s'y
parcourent une à une sur l'arrêt MEMORY, qui les charge au passage (comme dans EQ10S).

## BUILD37 (24/12/2026) : LEARN, l'égalisation proposée par l'écoute

Demande de Rémy : il joue 30 secondes, l'égaliseur fait le réglage ; aux encodeurs seulement, très visuel,
et — essentiel — pouvoir comparer avant et après. Dans l'égaliseur, pas dans le Finisher.

- **Un arrêt LEARN de plus sur l'anneau**, après LINK, dans les deux éditions (EQ10S et EQ10 SUB).
  Trois états, l'encodeur 1 est tenu pendant les deux derniers :
  1. *prêt* — encodeur 2 : la cible (GUITAR, VOICE, MY REF, SET REF) ; encodeur 3 : START. L'écran montre
     la forme de la cible.
  2. *écoute* — trente secondes **de son** (les silences ne comptent pas : PLAY! s'affiche et le décompte
     attend). Dix barres montrent en direct, bande par bande, ce qui est en trop (vers le haut) ou en
     manque (vers le bas) par rapport à la cible ; une ligne se remplit en bas. Encodeur 3 : STOP, rien
     n'a changé.
  3. *comparaison* — la proposition joue. Encodeur 2 : à gauche BEFORE, à droite AFTER ; ce qui est
     affiché est ce qui est entendu (barres pleines, nom allumé ; l'autre courbe en tirets). Encodeur 3 :
     KEEP, garde ce qu'on entend à ce moment-là.
- **La mesure** (`eq-learn.h`) : dix filtres passe-bande à une octave d'écart sur l'ENTRÉE (avant l'EQ),
  trois cellules chacun (une seule laissait passer la voisine à −7 dB et faussait un spectre pentu).
- **La proposition** : 70 % de l'écart à la cible, borné à ±6 dB, un peu lissé sur les voisines, largeur
  d'une octave partout ; puis toute la courbe est décalée pour sortir **au même niveau** que celle
  qu'elle remplace — sinon la plus forte gagne toujours la comparaison. Elle REMPLACE la courbe de
  l'entrée en main (en LINK, l'autre suit). Conséquence : une courbe proposée se lit par sa FORME ; la
  page de comparaison dessine donc chaque courbe autour de sa propre moyenne.
- **Les cibles** : GUITAR et VOICE sont écrites dans le source, **raisonnées** d'après les spectres à long
  terme habituels d'une guitare acoustique grattée et d'une voix chantée — pas mesurées sur le matériel
  de Rémy. MY REF est la sienne : SET REF écoute de la même façon et garde ce qu'il a entendu, une
  référence par entrée, dans un fichier à part (`…-ref.bin` à côté des mémoires ; le format du fichier
  des mémoires ne change pas).
- Aucun port ajouté. Les pieds d'EQ10S ne servent pas à LEARN.

Vérifié : `make bench` passe `test_learn` dans les deux éditions (37 contrôles chacune : un son qui a
déjà la forme de la cible reste plat à 0,8 dB près ; +8 dB à 250 Hz et −6 dB à 4 kHz sont entendus et
corrigés dans le bon sens ; les silences ne comptent pas ; BEFORE et AFTER sortent à moins de 1 dB l'un
de l'autre ; KEEP des deux côtés, STOP ; MY REF, son fichier, sa relecture au démarrage suivant), plus
`test_eq10s` et `test_eq10sub`. **EQ10S n'est plus identique au B34 là où un script fait le tour de
l'anneau** (un arrêt de plus : « n/16 », positions décalées) ; avec l'arrêt LEARN retiré de l'anneau il
l'est de nouveau sur a1, gal_c, fz0, fz5, fz11 — la différence est donc cet arrêt et rien d'autre.

**Pas vérifié / limites**
- Rien sur le Dwarf, et rien avec une vraie guitare ni une vraie voix : les essais jouent dix sinus.
  Que la proposition SONNE mieux, seule l'oreille de Rémy le dira ; c'est pour ça que KEEP ne garde
  que ce qu'il entend.
- Les deux cibles toutes faites sont le point faible. Si elles ne conviennent pas, MY REF est la voie.
- MY REF n'est pas dans l'état du pedalboard (fichier seulement, dans /data, qui survit aux
  réinstallations) ; une seule référence par entrée.
- Le résultat dépend de ce qui est joué pendant les trente secondes.
- L'égalité de niveau avant/après est calculée sur les dix bandes, pas mesurée en sortie : à 1 dB près
  dans les essais.

# TRIO écran : journal de reconstruction (B38 → B47), livré BUILD49

Sources de départ : `sources-existantes/trio/trio-ecran-BUILD38-sources` (TRIO ECRAN BUILD38 du 04/11/2026).
Référence : le bundle installé sur le Dwarf, `TRIOECRAN_BUILD47_AARCH64_20261123`
(`installes-2026-12-23/trio-ecran.lv2`). Résultat : `trio/sources`, étiqueté BUILD49.

Méthode : celle de MFX et de Voice. Le binaire installé tourne sous qemu sur un banc (`trio/bench`) à côté
du binaire reconstruit, avec le même scénario ; on compare le son, l'écran, tout ce qui part vers le Dwarf
(LED, libellés, valeurs, unités, jauges, demandes de port, MIDI) avec l'instant de chaque message, chaque
bande d'image envoyée, les 39 sorties de contrôle à chaque bloc et l'état du pedalboard. Quand le banc ne
suffisait pas à trancher, le code machine du B47 a été lu (`trio/re`).

## Ce que le B47 avait de plus que le B38

Retrouvé en comparant, puis recodé :

1. **Écran entièrement redessiné**, sur le cadre des autres plugins : trois cellules d'encodeur en haut
   (le réglage pointé, sa valeur, le tempo — `NO TEMPO`, `133 BPM` ou `SYNC 100`), deux pieds en bas.
   - PERCU : le dessin de l'instrument, son nom en grand, le suivant dessous (`>SNARE`) ; à la frappe le
     dessin s'inverse. Si une boucle tourne dessous : son nom et sa jauge.
   - SEQ, RHYTHMS, FAVS : la tête de page (nom du mode sur un onglet, `BAR 1/2`, et à droite `BEAT 3`, le
     style, `READY`, `HIT AGAIN`, `THEN SEQ`… ou le message du moment sur un onglet), la grille en carrés
     avec les chiffres des temps, la tête de lecture en colonne inversée.
   - Paire de styles ou de favoris : les deux noms en cartouches (celui qui joue est plein), la grille dessous.
   - Choix d'un style ou d'un favori : liste de trois, celui du milieu en grand.
   - Encodeur 1 tourné : `SET n/25 | VALUE | tempo` et la liste des réglages, quatre à la fois.
   - FAVS sans favori : `NO FAVORITE / SAVE ONE FROM SEQ`.
2. **Le pied gauche de l'écran est le switch qui choisit** (`hit_r`, `sw1`), le pied droit celui qui joue
   (`hit_l`, `sw2`). `sw1` et `sw2` ont été inversés par rapport au B38. « LIBELLÉ VALEUR » sur une ligne
   quand ça tient dans la cellule, sinon le libellé seul.
3. **Le switch qui choisit décide au relâchement**, selon la durée de la tenue (le B38 déclenchait l'action
   longue à 1,5 s pendant la tenue) : moins de 1,5 s l'action courte, à partir de 1,5 s l'action longue,
   à partir de 3 s **le mode suivant**, au-delà de 5 s rien. Pendant la tenue l'écran annonce ce que fera le
   relâchement : dès 0,25 s `PAIR?` et la cellule se remplit ; à 1,5 s une ligne `LET GO: PAIR` et la
   cellule passe à `SEQ?` ; à 3 s `SEQ` allumé. L'action qui fait du bruit (son suivant, clic de tempo)
   reste faite à l'appui.
4. **Changement de mode au pied** (tenue de 3 s) : le port `mode` est réécrit par l'hôte, la page web et la
   liste des réglages suivent ; si une boucle tourne, le mode bascule en fin de cycle (`THEN SEQ`).
5. **La paire de sons de PERCU refaite.** Première tenue : `CHOOSE`, les deux dessins côte à côte, chaque
   pied fait défiler SON son (au relâchement, en sautant celui de l'autre pied). Tenir l'un ou l'autre
   1,5 s : `LOCKED`, la paire est gardée. Dans la paire : tenir le switch qui choisit = choisir de nouveau,
   tenir celui qui joue = revenir à un seul son (`SOLO`). Ensuite `PAIR` rappelle directement la paire
   gardée. Dans la paire, la moitié du pied qui frappe s'inverse.
6. **LED** : le switch qui joue est éteint à l'arrêt, vert quand ça tourne, rouge quand ça tourne en SEQ
   hors transport (le pied enregistre) ; le switch qui choisit est bleu ; le battement est vert sur le temps
   fort, bleu sinon.
7. **Tout en anglais** : les 25 réglages (BARS, BEATS, UNIT, SND ON, PITCH, DECAY, TONE, SND L, SND R, FAV,
   CHORDS, KEY, GRID, VOICING, COLOR, BAR/CHD, SYNC…), leurs valeurs (YES/NO, BLOCK, ARPEGGIO, STRUM,
   BASS-CHRD, WALTZ, TRIAD, 7TH, 9TH), les modes (RHYTHMS, FAVS), les messages (GO, NONE, COPIED, SAVED,
   EMPTY, UNDONE, REDONE, PAIR), les pieds (HOLD=CLR, SAVE, BROWSE, SELECT, > PLAYS, NEXT), les sons
   (TAMB, FINGERS), les styles (WALTZ, MARCH), les grilles (ANDALUS, DORIAN, AUTUMN), les unités (SET1.2,
   MUTED, IN LOOP, PLAYING, 2 HITS, BAR 1/2).
8. **Sous l'horloge du looper, TRIO ne démarre plus tout seul.** Dans le B38, l'arrivée de l'horloge (MIDI
   ou CV) lançait la boucle dès qu'il y avait quelque chose à jouer. Dans le B47 elle ne lance rien : une
   boucle qui tournait continue sur le temps du looper, sinon l'écran dit `START SYNC` et attend le pied.
9. **Nom de page** affiché une seconde sur un onglet à l'apparition de la page ou quand le nom change
   (`pn_show`, `pn1_0..15`) : 17 ports en fin de liste (170 → 187). Aucun port existant n'a changé.
10. **Une image part entière ou attend** (comme Voice) : le B38 envoyait les bandes au fil du budget.

Le son (kit, voix, accompagnement, MIDI), le séquenceur, les favoris et leur format d'état n'ont pas
changé : le kit de `perc_kit.h` est identique à l'octet.

## Écarts voulus avec le B47

- **Trois messages encore en français dans le B47 sont traduits** : `SAUVER?` → `SAVE?`, `ECRASE?` →
  `REPLACE?`, `SEUL` → `ALONE` (l'horloge du looper a disparu, TRIO continue). C'est la règle « tout en
  anglais sur le Dwarf ». Le banc compile avec `-DTRIO_WORDS_B47` pour dire ces trois mots comme le B47 et
  pouvoir comparer tout le reste au pixel ; le bundle livré dit les mots anglais.
- L'étiquette : `TRIOECRAN_BUILD49_AARCH64_20261223`. Aucun numéro n'est affiché à l'écran.

## Ce qui n'est pas repris tel quel, et ce qui reste douteux

- **La couche de dessin.** Le B47 a la sienne (une image avec largeur, hauteur et pas, ses fonctions de
  texte et de rectangle). L'écran est récrit ici sur le kit commun à MFX et Voice (`remy-ui.h`,
  `stage-kit.h`, `stage-fonts.h`, copies identiques à l'octet, vérifiées par `make check`). Les polices sont
  les mêmes ; les images sont identiques au pixel.
- **Les dessins des seize instruments** sont tracés dans le B47 par seize fonctions (traits, cercles). Ici
  ce sont des images (`src/trio-icons.h`) relevées sur les écrans du B47 par `bench/mkicons.py`, 45 × 31
  points chacune. Vérifié : chacune ressort identique sur la page à un son et sur les deux moitiés de la
  page de paire. Pour retoucher un dessin il faudra retoucher l'image, pas un tracé.
- **Gardé bien qu'inutile**, parce que le B47 le fait : l'onglet du nom de page garde ce qu'il recouvre
  pour pouvoir le remettre (`TsTag`), alors que l'image est redessinée entière à chaque fois — il n'y a
  jamais rien à remettre. Et `COUNT-IN` à droite de la tête : rien n'arme plus ce décompte (déjà dans le
  B38). Candidats à la suppression.
- **Non repris**, parce que mort dans le B47 : une variable jamais mise à 1 (`fired_r`), une liste de choix
  d'un son que plus rien n'appelle, un compteur de mots coupés (mesure de banc).
- **La paire verrouillée est enregistrée dans le pedalboard (BUILD49, écart voulu avec le B47)**, dans une
  propriété à part (`#pair`, 6 octets : `TRP1`, son gauche, son droit), écrite seulement quand une paire
  est verrouillée. Les favoris (`#favs`) ne changent pas d'un octet : un pedalboard du B47 se relit tel
  quel (pas de paire), et le B47 relit un pedalboard du B49 en ignorant la paire. Une paire invalide
  (son hors liste, deux fois le même) est refusée. Vérifié par `make test` et par `bench/state.sh`.
- **Sans la fonction « demande de changement de port » de l'hôte**, le mode choisi au pied ne tient pas (le
  port le ramène). Le Dwarf l'a ; c'est le comportement du B47.
- **Les descripteurs et l'interface web** (`trio.ttl`, `modgui/`) sont ceux du bundle installé, copiés
  tels quels. Les scripts qui les généraient (`gen_ttl.py`, `gen_gui.py`, B38) ne produisent pas le
  descripteur d'aujourd'hui ; ils sont rangés dans `sources/ancien-b38/` avec l'ancien écran et les anciens
  bancs, pour mémoire. `make check` vérifie le descripteur contre le source (187 ports, même ordre).
- `REPLACE?` fait huit lettres : sur l'écran texte du firmware (sept signes) il s'affiche `REPLACE`, et sur
  l'écran dessiné `BAR 1/2` s'efface le temps du message (0,7 s) faute de place.

## Vérifications

Faites le 23/12/2026, sur le banc (qemu), **rien sur le Dwarf** :

- `bench/all.sh` (le build du banc, avec les trois mots du B47) : **55 scénarios, tous identiques au B47** —
  son (écart 0), 1 682 écrans au pixel, 53 101 messages avec leur instant (27 613 jauges, 7 709 LED,
  6 937 valeurs, 6 140 libellés, 1 393 unités, 524 demandes de port, 546 messages MIDI), 35 356 bandes
  d'image envoyées, les 39 sorties de contrôle sur 738 552 blocs. Dedans : 10 galeries (les 16 instruments,
  PERCU et sa paire, SEQ, RHYTHMS, FAVS, la liste des 25 réglages, le nom de page, 9 mesures différentes
  de 2/4 à 12/8, sons coupés, mode en attente), 4 scénarios d'horloge (MIDI, rampe CV, réglage SYNC,
  horloge qui cesse sans stop) et 36 séances au hasard de 50 gestes, dont 12 avec une horloge qui va et
  vient.
- Mêmes résultats sur quelques séances avec des contrôles qui annoncent moins (`CAPS=7`, `CAPS=6`).
- `bench/state.sh` : même état écrit (12 517 octets de texte), et chacun relit l'état de l'autre : son,
  messages, écrans et état réécrit identiques.
- Le bundle livré (mots anglais) contre le B47 : seuls écarts, l'onglet `SAVE?` / `REPLACE?` au lieu de
  `SAUVER?` / `ECRASE?` et l'unité `ALONE` au lieu de `SEUL` (vu sur `gal_q` et `sy_a` ; `fz9`, `gal_g`,
  `sel1` identiques).
- Lecture du binaire : 27 fonctions du B47 se retrouvent identiques instruction pour instruction dans le
  build reconstruit (état, géométrie, temps, MIDI, voix, modes, réglages…), et `sw_texts` et `on_step` aussi
  quand on force les mêmes mises en ligne. `run`, `update_screen` et l'écran ne se comparent pas ainsi
  (autre couche de dessin, autre découpage) : pour eux c'est le banc qui fait foi.
- `make check` : 187 ports dans le source et dans `trio.ttl`, dans le même ordre ; le kit dans l'ordre de
  ses blocs de ports ; les six en-têtes partagés identiques à ceux de Voice.
- `make test` : 64 vérifications (gestes des deux switches, paire, mots, image, nom de page) sous
  AddressSanitizer et UBSan, 0 échec ; six erreurs introduites exprès sont toutes détectées.
- `make` : aarch64, libc seule, GLIBC 2.17 au plus, étiquette présente.

Ce que le banc ne voit pas : la machine elle-même (LED réelles, écran, latence), et un écran d'une autre
taille que 128 × 64.

**Deux erreurs de méthode trouvées en route**, à garder en tête pour les autres plugins :

1. Le banc annonçait des contrôles qui ne savent afficher que LED, libellé et valeur. TRIO n'écrit que ce
   qu'un contrôle annonce : unités et jauges n'étaient donc jamais émises ni comparées. C'est en corrigeant
   ça qu'est apparu `POSE1.2` (B38) là où le B47 dit `SET1.2`. Le banc annonce maintenant 0, comme le Dwarf
   (« tout »). **Voice et MFX ont été vérifiés avec le même défaut** : leurs unités et jauges n'avaient pas
   été comparées, contrairement à ce que disaient leurs notes. Refait depuis : Voice 56/56 identiques ; MFX
   51/51 dans les deux éditions avec l'écran dessiné, mais son écran TEXTE (sans l'écran dessiné) n'est pas
   celui du B77 — voir `mfx/NOTES.md`.
2. L'horloge du looper n'était pas simulée. En l'ajoutant au banc (`clock`, `ramp`) est apparu le point 8
   ci-dessus (TRIO ne démarre plus seul).

## Le banc

    cd trio/bench
    ./build.sh            # new.so depuis ../work (avec les trois mots du B47)
    ./one.sh gal_q.txt    # un scénario : une ligne de bilan, le détail dans out/gal_q/
    ./all.sh              # toute la batterie, deux à la fois
    ./state.sh            # l'état du pedalboard, lu par chacun des deux
    python3 sheet.py gal_q both /tmp/q.png    # planche des écrans, B47 et reconstruit côte à côte

Commandes d'un scénario : `set symbole valeur`, `addr symbole`, `run secondes`, `show screen 1 128 64`,
`hide 1`, `snap nom`, `save fichier`, `load fichier`, `clock bpm` (horloge MIDI ; 0 = stop, négatif = les
ticks cessent sans stop), `ramp période` (rampe CV 0–10 V du looper ; 0 = arrêt). `CAPS=` donne ce que les
contrôles disent pouvoir afficher (TRIO n'écrit que ce qu'un contrôle annonce ; 0, comme sur le Dwarf, vaut
« tout »).

Les chemins sont ceux de l'espace de travail (`/home/claude/trior`, le B47 dans `/home/claude/dw`).

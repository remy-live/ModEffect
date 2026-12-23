# MFX : journal de reconstruction (B57 → B77)

## Acquis (23/12/2026)

- Compilateur identique : les sources B57 recompilées donnent un `.text` et un `.rodata`
  **identiques à l'octet** au binaire B57. Le critère final peut donc être l'identité du code
  machine avec le B77, fonction par fonction (`re/fmatch.py`).
- Le `.ttl` du B77 date chaque ajout dans ses commentaires :
  B62 encodeurs 4-6 « fine » + `scene_next` ; B64 widget `screen2`, `nav2`, `validate2` ;
  B67 miroir d'écran web (`scr00..31`, `web_*`) ; B68 `tuner_nav` ; B71 retour MC6 (`mc_*`) ;
  puis noms de page (`pn_show`, `pn1_*`, `pn2_*`).
- Ports 135..222 : scene_next 135, nav2 136, validate2 137, web_nav 138, web_validate 139,
  web_enc1..3 140-142, web_watch 143, scr00..31 144-175 (sorties), tuner_nav 176, mc_midi 177
  (atom out), mc_ch 178 (défaut 16), mc_drive..mc_reverb 179-187, mc_test 188, mc_diag 189 (sortie),
  pn_show 190, pn1_0..15 191-206, pn2_0..15 207-222.
- Écran entièrement redessiné (3 cellules d'encodeur en haut, nom de l'effet, 2 pieds en bas).

## Mesuré au banc sur le B77

- MC6 : à 1,00 s un « bonjour » envoie l'état (Clear Toggle) de chaque effet qui a une lettre ;
  ensuite CC2 (on) / CC3 (off), valeur = lettre − 1, canal `mc_ch`. Changer de canal ou de lettre,
  ou toucher `mc_test`, renvoie tout. `mc_diag` compte les messages.
- Switch dédié d'un effet (`drive_on`…) : **adressé** à un footswitch du Dwarf, une impulsion bascule
  (comme le B57). **Non adressé** (MIDI, web), le port est lu en niveau : 1 = allumé, 0 = éteint.
- LED d'un effet allumé : couleur 2 (au lieu de 1 dans le B57).
- Son, effet tenu allumé, contre le B57 : solo identique ; chorus = gain pur +1,60 dB ;
  drive, fuzz, delay, trémolo, octave, ampli, réverbe diffèrent (niveaux et réglages).

## Fait et vérifié contre le B77 (23/12/2026)

- Ports 135..222 déclarés (`mfx.c`, énumération des ports).
- `mc6-feedback.h` : retour vers le MC6. Sur 8 scénarios (`bench/mcs_*.txt`, `mc2.txt`, `nav1.txt`),
  les messages MIDI et `mc_diag` sont identiques au B77.
- Switches dédiés lus en niveau quand aucun footswitch du Dwarf ne les tient ; `amp_on` et
  `reverb_on` toujours en niveau.
- Réécriture des ports ON (`sync_on_ports`) : mêmes demandes à l'hôte, dans le même ordre.
- LEDs : vert pour tout effet allumé.

## Outils (`re/`)

- `worklist.sh` : compile, apparie chaque fonction à celle du B77 et liste ce qui n'est pas encore identique.
- `fd.py nom` : les instructions qui diffèrent pour une fonction.
- `layout.py`, `offmap.py` : disposition de la structure `Mfx` dans les sources et dans le B77.

État : 33 fonctions sur 121 identiques au B77. Les moteurs de réverbe, d'ampli, d'octave et de
splice sont identiques ; le son ne change que dans `sat_init` / `sat_run` (drive et fuzz) et dans `run`.
LEDs : ampli et réverbe en vert, accordeur en rouge ; plus de popup de build au démarrage.

## Son (fait le 23/12/2026)

Lu dans le code machine du B77 puis vérifié à l'oreille du banc (`bench/fxaudio.sh`, `bench/audio2.sh`) :

- Fuzz : anti-repliement par primitive (ADAA du premier ordre, tables en double de 4097 points) ;
  filtres de suréchantillonnage elliptiques d'ordre 6 à 48 kHz (trois sections au lieu de deux).
  `sat_init` et `sat_update` sont identiques au B77 à l'instruction près.
- Niveaux : fuzz −3,9 dB, drive −1,9, ampli −2,7, octave +1,0, chorus +1,6, trémolo −1,9 ;
  delay : le son direct cède 0,7 dB ; réverbe : +0,7 dB et son direct en 1 − mix².
- Résultat : les 9 effets seuls, puis 23 jeux de réglages (types, voix d'ampli et d'octave, gates,
  menus, chaîne, tout allumé) : écart maximal avec le B77 de 2e-5 (−93 dB), le plus souvent 1e-7.
  Delay, solo et gate sont identiques au bit près. L'écart restant est de l'arrondi (ordre des
  opérations), à résorber en rendant `run` identique.

## Écran 1

Le B77 dessine avec les quatre polices du Stage Looper (`stage-fonts.h`) et la même mise en page :
3 cellules d'encodeur en haut, corps, 2 cellules de pied en bas (`mfx-stage.h`).

Identique au B77 au pixel près (galeries `bench/gal*.txt`, `t_pair*.txt`, environ 250 images) :
- page d'un effet (les neuf, éteints et allumés, ampli compris) ;
- page accordeur (`tuner_screen.c` : corps seul, mots en anglais, LED rouge / verte) ;
- cartouches HOLD (avec barre), MODE, PAIR LOCKED, PAIR CHOOSE ;
- mode paire : choix (chaque switch fait défiler son côté), verrou (appui long de l'un ou l'autre),
  dernière paire retenue, retour au choix (switch 1 tenu), sortie (switch 2 tenu), cellule de pied
  qui se remplit pendant l'appui. Les huit dessins sont des images (`tools/icons/*.pbm` →
  `src/mfx-icons.h` par `tools/make_icons.py`), reprises pixel pour pixel de l'écran du B77.

## État au 23/12/2026 — MFX BUILD78 et MFX Acoustic BUILD33

Les deux bundles se compilent depuis `mfx/sources` (`make`) et sont, sur le banc, **identiques
aux builds installés** (MFX B77, MFX Acoustic B32) :

| Ce qui est comparé | Résultat |
|---|---|
| Son, les 9 effets seuls, 23 réglages, chaînes complètes | identique au bit près (électrique) ; au bit près ou à 1 bit de poids faible (acoustique) |
| Les deux écrans (`screen`, `screen2`), pixel par pixel | identiques sur les 51 scripts, pour les deux éditions |
| Messages au Dwarf (LEDs, libellés, rappels de ports), à l'instant près | identiques sur les 51 scripts |
| MIDI vers le MC6 | identique |
| État enregistré (`#state`, `#scene_names`) | fichier identique à l'octet ; relecture croisée identique |
| Liste d'affichage envoyée à la page web | identique à tous les relevés ; flux identique bloc à bloc sauf deux passages de moins de 0,1 s |

Dernier passage complet (`bench/allboth.sh`, heures des LEDs comprises) : 49 / 51 et 48 / 51 ;
les cinq écarts (recentrage des encodeurs web un bloc trop tôt ; voyant du switch 1 pendant le
choix d'une paire) ont été corrigés ensuite et repassés un par un. `make test` : 154 vérifications.

**Rien n'a été installé ni essayé sur le Dwarf.**

### Ce qui a été trouvé en route

- Le B77 n'envoie pas des pixels à la page web mais la **liste des formes** dessinées
  (`remy-ui.h`), sur `scr00..31` (`web-mirror.h`). Tout le dessin passe par là, accordeur compris.
- Les niveaux par effet (« homogénéité ») ne sont pas les mêmes dans les deux éditions ;
  ils sont repris au dernier bit des binaires (`TRIM_*` dans `mfx.c`).
- Le script de la page web du B77 explique les « Couldn't address parameter » : le battement
  `web_watch` partait avant que le Dwarf connaisse le plugin (corrigé côté page depuis B69b/B70).

### Ce qui n'est pas du code « compris » — à valider par Rémy

1. **Dessins du mode paire.** Les parties droites sont des formes (`sg_icon`), relevées dans la
   liste du B77. Les courbes, arcs et notes sont des images (`tools/icons/*.pbm`) reprises de
   l'écran : la formule d'origine n'est pas retrouvée.
2. **Écran 2 pendant le choix d'une paire** : le B77 écrit « 1 NOM » allumé au pied droit.
   Reproduit tel quel sans en connaître la raison (commentaire dans `sg_feet`).
3. **Règles déduites de scripts, pas lues dans le binaire** : retour du mode paire (à l'endroit
   d'ouverture, ou au dernier effet joué si on l'a ouvert depuis l'un des deux) ; encodeurs à
   l'ouverture d'une paire connue ; voyant du switch 1 pendant le choix ; durée de l'étiquette
   de nom de page (1 s, une image de plus à l'apparition) ; bouton de la réverbe rappelé un bloc
   après les autres ; clic de la page web tenu 60 ms.
4. **Cadence des images** (`ms_watch`, `ms_moving`) : l'état de l'ancien écran animé (zoom,
   glissement d'ampli) est conservé comme dans le B77. Il ne dessine plus rien mais décide encore
   QUAND une image part après un déplacement. À retirer si Rémy accepte que la cadence change.
5. **`amp_pick`** (choix de l'ampli au pied) : plus aucun geste ne l'ouvre dans le B77 (l'appui
   long sur l'ampli ouvre le mode paire). Le code est resté ; à retirer ou à rebrancher.

### Écarts connus avec le B77

- Miroir web : deux listes de passage diffèrent pendant moins de 0,1 s (cartouche HOLD sur la
  page d'attente de l'accordeur ; une liste envoyée une période plus tard après `page2`).
- Le binaire lui-même n'est pas identique instruction pour instruction (`run` et
  `read_controls` sont écrits autrement) : l'identité est celle du comportement mesuré.

### Reste à faire

Essai sur le Dwarf. Puis Voice (B9 → B21), TRIO (B38 → B47), Finisher (B10 → B14), EQ10S,
Tuner écran, Whammy, Tuner duo.

## Relevés d'origine (pour mémoire)

Relevé sur le B77, reste à écrire :
- NAV tenu hors paire : à 0,5 s la cellule gauche dit PREV et se remplit jusqu'à 2,0 s ;
  relâché entre les deux = effet précédent ; à 2,0 s la page SCENES s'ouvre.
- Page SCENES (`bench/b77-ecran1-scenes.png`) : bandeau SCENE n/4 | SCENES | NAME ; quatre lignes
  « n NOM contenu » avec PLAYING / EMPTY ; pieds NEXT | GO (ligne enregistrée) ou SAVE (ligne vide) ;
  SAVE ferme la page avec le cartouche « SCENE / n SAVED » ; pastille « Sn » en bas à droite des pages
  d'effet ; encodeur 1 = ligne, encodeur 3 = éditeur de nom (NAME Sn | CURSOR | LETTER, huit
  positions, OK / CANCEL), le nom s'écrit devant le contenu.
- Tap tempo (deux carrés, « 400 MS », TAP TEMPO / TAP AGAIN, cartouche TEMPO).
- Écran 2 (P2 FINE), miroir web, noms de page.

## Observé, pas encore reproduit

- VALIDATE agit au **relâchement** (barre de progression `=....` pendant l'appui) ; le B57 agit à l'appui.
- Plus de popup « BUILD nn » au démarrage.
- Ampli et réverbe : LED verte ; accordeur : LED rouge.

## À faire

1. Descripteur et interface web du bundle. 2. Gestes des deux switches (relâchement, appuis longs).
3. Popup de démarrage, LEDs restantes. 4. Écran 1. 5. Écran 2 et ses switches. 6. Scènes et noms. 7. Miroir web. 8. Noms de page.
9. Son de chaque effet. 10. MFX Acoustic B32. 11. Tests, vérificateur, livraison.


## B79 / B34 (23/12/2026, après la reconstruction de Voice)

En lisant le B21 de Voice, qui partage ce code, un écart est apparu dans MFX B78 / B33 : avec
« Show page name » coupé, le B77 n'affiche jamais l'étiquette de nom (ni quand le nom change, ni si on
coupe pendant qu'elle est levée) ; le B78 l'affichait au changement de nom. Corrigé (`mfx-screen.h`),
scénario `bench/pnoff.txt` ajouté : identique au B77 et au B32, ainsi que `pn1` à `pn3`.

Passage complet refait sur ces sources (`bench/allboth.sh`, instants des LED compris) : écrans et
messages identiques sur 51 scénarios sur 51 en électrique (contre le B77) et 51 sur 51 en acoustique
(contre le B32). C'est le premier passage complet depuis les trois dernières corrections du B78.

## Correction du banc, et un écart trouvé (23/12/2026, pendant TRIO)

Le banc annonçait des contrôles qui ne savent afficher que LED, libellé et valeur (`caps = 7`) ; MFX
n'écrit que ce qu'un contrôle annonce, donc **unités et jauges n'étaient ni émises ni comparées**. Le banc
annonce maintenant 0, comme le Dwarf (« tout »). Batterie refaite (`allboth.sh`) : **51/51 en électrique
contre le B77, 51/51 en acoustique contre le B32**, écrans et messages identiques.

Mais ces 51 scénarios montrent presque tous l'écran dessiné, et quand il est affiché MFX n'envoie pas de
texte au firmware. En rejouant cinq scénarios SANS l'écran dessiné (`bench/text.sh`), **deux sur cinq
diffèrent du B77** (`gal3` : 26 lignes, `p2a` : 154 lignes ; `t_pair1` : 11 ; `hold1` et `mc1` identiques) :
le son et les LED sont les mêmes, ce sont les TEXTES envoyés à l'écran texte du firmware qui ne sont pas
ceux du B77 — par exemple, pendant le choix d'une paire, le B77 écrit `PICK 1 / DRIVE` là où la
reconstruction écrit encore `FUZZ / NEXT` (héritage du B57), et il n'écrit pas la barre `====...` pendant
une tenue ; en page 2, des valeurs et jauges d'encodeurs partent en plus.

**L'écran texte du firmware de MFX n'est donc pas reconstruit à l'identique** — seulement l'écran dessiné,
le son, les LED, le MC6 et la page web. À faire : passer toute la batterie par `text.sh` et recoder ce
chemin. Sans effet tant que la page du Dwarf qui porte MFX affiche son écran dessiné.


## Reprise complète au banc aléatoire (23/12/2026, soir) — ce que les 51 scénarios ne voyaient pas

**Le constat.** Les 51 scénarios d'origine étaient des galeries écrites à la main : un geste, une attente, une
photo. Ils ne photographiaient jamais PENDANT une tenue, ne dataient que les LED, ne comparaient ni les bandes
envoyées à l'écran ni les sorties de contrôle, et n'essayaient presque jamais sans l'écran dessiné. « 51/51
identiques » était vrai et ne prouvait pas grand-chose. MFX n'avait pas le banc de TRIO ; il l'a maintenant.

**Le banc (`bench/`).**
- `gen_fz.py graine [n]` : une session au hasard — pieds courts, tenus et lâchés à toutes les durées (photo au
  milieu de chaque tenue), les deux pieds ensemble, encodeurs des deux pages et de la page web, réglages,
  chaîne, scènes, paire, tap, les deux écrans qui vont et viennent, une note pour l'accordeur. Une graine sur
  quatre sans écran dessiné, une sur trois avec tous les contrôles adressés.
- `fz.sh script...` : le B77 et la reconstruction sur le même script, avec le `dbench2` de TRIO. Comparés : le
  son, chaque écran photographié, CHAQUE message avec son instant (libellés, valeurs, unités, jauges, LED,
  popups, demandes de port, MIDI), chaque bande envoyée à l'écran, chaque sortie de contrôle bloc par bloc
  (sauf `cpu_us`, une mesure de temps) — donc aussi la liste de dessin envoyée à la page web.
- `why.py run` (premier message différent, avec les gestes), `see.py` (écrans côte à côte), `fine.py` (photo
  toutes les 16 ms sur un intervalle), `probe.sh` (une version seule : quand son écran change),
  `weblist.py run t` (la liste de dessin que tient la page web, des deux côtés).

**Ce qui n'était pas celui du B77, relu dans le B77 et recodé.**
1. *Faces texte pendant le choix d'une paire* : `PICK 1` et l'effet en main (héritage B57 que le B77 garde),
   pas les deux effets parcourus.
2. *Tenues dans la paire* : le B77 ne passe pas par l'annonce `HOLD`, il tient deux avancements (un par pied,
   `pair_hold_nav` / `pair_hold_val`) et redessine à chaque vingtième. La reconstruction recalculait à la
   volée. Même chose pour le pied 1 hors paire (`nav_stage`, `nav_prog`).
3. *Scènes* : la page se ferme seule après 12 s (`scn_idle`) ; le pied 2 TENU sur une scène l'écrase
   (`SAVE`, case qui se remplit, `scn_hold`) ; en écriture de nom le pied 2 valide À L'APPUI ; avec la page
   ouverte, la tenue du pied 2 n'ouvre plus ni paire ni tempo ; un cran d'encodeur = un pas, quelle que
   soit la vitesse ; le popup du nom part du pied 1.
4. *Page web* : ses deux pieds (tout changement du port = un appui de 60 ms, prolongé s'il change encore) et
   ses trois boutons. Les boutons étaient une invention : le B77 compte leur course en crans et la donne à
   l'encodeur du Dwarf correspondant en déplaçant « ce qu'il a lu la dernière fois » ; un bouton laissé près
   d'une butée est renvoyé au milieu après 0,4 s de repos.
5. *Encodeurs de la page 2 (4-5-6)* : tournés depuis le devant, ils retournent la pédale d'eux-mêmes
   (`back_enc`) tant que le second écran n'a jamais été montré (`scr2_seen`) ; un encodeur de la page 1
   rend le devant. Ce dos-là se dessine « un réglage par encodeur » quand l'effet en a trois ou moins.
6. *Les deux pieds de l'écran* (`sg_feet`) : réécrits d'après `f_11d60`. Le pied 2 est l'effet en main quand
   rien d'autre ne se passe, sinon ce que le plugin écrit sur la face texte (nom + état), ajusté à la case
   par `sg_face` — d'où le « 1 FENDER » resté incompris : c'est `PICK 1` + `FENDER` qui ne tient pas.
7. *Devant ou dos* : le côté dessiné est celui qui est plus qu'à moitié en vue (`pg >= 0.5`), pas l'état
   `back` — 0,16 s d'écart quand on retourne la pédale pendant qu'autre chose bouge.
8. *Paire* : la dernière paire verrouillée est gardée à part (`pair_known_nav/val`) et vérifiée à
   l'ouverture ; les encodeurs suivent le pied 1 à l'ouverture.
9. Bandeau : chaque écran oublie le sien quand IL disparaît ; jauge de tenue jamais vide (`sg_bar`).
10. MC6 : son horloge est le début du bloc (un bloc d'écart au premier envoi) ; `mc_diag` compté dans le
    bloc qui envoie.
11. Liste de dessin (page web) : ordre des étiquettes de coin (CUT, scène, LP).
12. Popups : `PAIR LOCKED` au pied 1 part du pied 2 ; `SCENE <nom>` part du pied 1.

**Point de méthode.** Le dessin et une partie des gestes de MFX avaient été reconstruits « à l'image » : écrire
du code jusqu'à ce que les écrans des scénarios coïncident. Chaque écart ci-dessus vient de là. Tout ce qui
est listé a été relu dans le désassemblé (`f_1b120` les contrôles, `f_11d60` les pieds, `f_17a50` la page,
`f_123c4` le dos, `f_199d4` la cadence) et transcrit. Ce qui n'a pas été relu instruction par instruction
reste « à l'image » et n'est garanti que par le banc aléatoire.
13. *Accordeur* : seuls les deux pieds l'atteignent (un clic sur la page web ne coupe ni ne rend le son).
14. *Sortie de la paire* : toujours là où le mode a été ouvert (la reconstruction revenait sur le dernier
    effet joué quand on était parti de l'un des deux).
15. *Scènes* : une ligne vide dit `EMPTY` même si c'est la dernière demandée.
16. *Forme courte du dos* (un réglage par encodeur) : la case allumée est celle de la ligne en main telle que
    la forme longue la compte ; au-delà des réglages, la troisième case s'allume sans nom et aucune ligne.
17. *Accordeur* : le dièse est petit, au-dessus de l'octave.

**État des sessions aléatoires (électrique, contre le B77).** Graines 0 à 27 (40 gestes) : toutes identiques.
Graines 28 à 59 (60 gestes) : 29 identiques ; les 3 autres (35, 54, 55) ont le son, tous les messages, tous
les écrans photographiés identiques, et UNE image qui part un pas d'écran (40 ms) plus tard dans le B77,
juste après l'ouverture d'une paire ou son retour au choix. Pas encore expliqué : en scénario simple
(`pr5`, `pr6`) les deux versions sont à l'heure l'une de l'autre.

**Fichier de référence abîmé puis rétabli.** Pendant ce travail j'ai vidé par erreur
`mfx-acoustic-screen.ttl` dans mon dossier de référence (un outil lancé avec un joker a pris ce fichier pour
sa sortie). Rétabli depuis `installes-2026-12-23/` du dépôt, vérifié identique octet pour octet ; l'outil
refuse maintenant d'écrire dans un `.ttl`. Rien sur le Dwarf ni dans le dépôt n'a été touché.

## B80 / Acoustic B35 (24/12/2026) — les trois derniers écarts, expliqués et corrigés

Les deux batteries lancées la veille (graines 60 à 83 pour l'électrique, `az0..23` pour l'acoustique) ont
donné 40 séances identiques sur 46. Les six autres se ramenaient à trois causes, toutes lues dans le binaire :

1. **« Une image part un pas plus tard »** (fz35, 54, 55, 72, 83, az10, az12, az16) — c'était l'écart
   « inexpliqué » de la veille. Le B77 applique la règle « une image part entière ou attend » : il chiffre
   d'abord tout ce qui a changé, et s'il ne peut pas tout payer (et que cela tient dans le seau de 1100
   octets), rien ne part. Mon `ms_flush` envoyait les bandes qu'il pouvait payer. Lu dans `f_41f0`,
   recopié de TRIO (`ms_band_span`, `ms_flush`). Ne se voit que quand les jetons manquent : rare.
2. **`select` sur l'accordeur quand `tuner_nav` vaut 0** (az10) : dans le B77 et le B32, `slot_visible()`
   (`f_6710`) dit lui-même que l'accordeur est invisible quand `tuner_nav` est à 0 ; chez moi la règle
   n'était que dans `slot_step()`. SELECT = 10 tombait donc sur l'accordeur au lieu de le sauter.
3. **Pied « scène suivante » relâché** (fz66) : le B77 marque l'affichage à refaire à chaque relâchement,
   même quand aucune scène n'est rangée. Visible seulement dans l'accordeur (l'aiguille envoyée datait
   d'un rafraîchissement plus tôt : 0,496 au lieu de 0,493).

Après correction, avec les builds figés `base5.so` / `base5A.so` : les huit séances en cause identiques,
plus 24 séances électriques (dont fz54, 55, 83) et 8 acoustiques rejouées, toutes identiques ; `make check`
(223 ports), `make test` (133 + 21 vérifications). Je n'ai **pas** rejoué les 110 séances au complet
après ces trois corrections (une séance MFX prend 1 à 3 minutes sous qemu) : 40 l'ont été.
Les binaires livrés (`make`, sans symboles) rejoués sur fz66, tn1 et az10 : identiques.

Il ne reste aucun écart connu entre le source et les B77 / B32 installés. Rien de cela n'est un essai sur
le Dwarf.

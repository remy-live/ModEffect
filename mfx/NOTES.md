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

## État au 23/12/2026 (soir)

Écrit depuis, et identique au B77 sur le banc (image pixel pour pixel, messages au Dwarf, MIDI) :
- NAV tenu (PREV à 0,5 s, scènes à 2 s), page SCENES, éditeur de nom (cases OK / CANCEL à
  l'encodeur), fermeture par le même appui long ;
- tap tempo (page, carrés qui battent, voyants bleus) ;
- tableau derrière l'accordeur (13 lignes : neuf effets CYCLE / CHAIN, quatre scènes SAVE / LOAD) ;
- dos d'un effet (port `page2`) : ROW n/tot | VALUE | IN ;
- mode paire : retour à l'endroit d'où il a été ouvert ;
- pieds Tap et Scene (`tap`, `scene_next` : court = scène suivante, tenu 1 s = enregistrer),
  `tuner_nav`, étiquettes CUT et LP ;
- écran 2 « P2 FINE » (`screen2`, `nav2`, `validate2`, encodeurs 4-6 : un réglage chacun quand
  l'effet en a trois au plus, sinon choisir / régler / chaîne) ;
- `remy-ui.h` : chaque forme est dessinée ET notée dans une liste d'affichage ;
  `web-mirror.h` : cette liste part sur `scr00..31` pour la page web. Listes identiques au B77
  à tous les relevés (web1, web2, web4).

Scripts du banc : 45 ; `bench/all.sh` les passe tous. Dernier passage complet (avant l'écran 2) :
33 sur 36 identiques, les 3 autres ne diffèrent que par l'ordre de deux messages dans le même bloc.

### Ce qui n'est pas du code « compris » — à dire à Rémy

1. **Dessins du mode paire.** Les parties droites sont des formes (`sg_icon`), relevées dans la
   liste d'affichage du B77. Les courbes, arcs et notes sont une image (`tools/icons/*.pbm`)
   reprise de l'écran du B77 : la formule d'origine n'est pas retrouvée.
2. **Écran 2 pendant le choix d'une paire** : le B77 écrit « 1 NOM » allumé au pied droit.
   Reproduit tel quel sans en connaître la raison (commentaire dans `sg_feet`).
3. **Retour du mode paire** : la règle (« ouvert depuis un de ses deux effets → le dernier joué ;
   sinon → l'endroit d'ouverture ») est déduite de quatre scripts, pas lue dans le binaire.

### Écarts connus avec le B77

- Son : résidu d'arrondi (au pire 2,6e-5), l'ordre des opérations de `run` reste à aligner.
- Trois scripts : un message de rappel de port (`req`) sort un bloc plus tôt ou plus tard.
- Miroir web : deux listes de passage diffèrent pendant moins de 0,1 s (cartouche HOLD sur la
  page d'attente de l'accordeur ; une liste envoyée une période plus tard après `page2`).

### Reste à faire

Noms de page (`pn_show`, `pn1_*`, `pn2_*`), pieds et encodeurs de la page web (`web_nav`,
`web_validate`, `web_enc1..3`), noms de scène dans l'état LV2, cadence d'envoi de l'image
(`ms_tick`), suppression des branches hors « screen edition » dans `mfx.c`, zéro avertissement,
MFX Acoustic B32, descripteur / modgui (ceux du B77 installé font foi), Makefile, tests par
fonction, livraison. Rien n'a été installé ni essayé sur le Dwarf.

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

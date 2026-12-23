# Voice Screen : journal de reconstruction (B9 → B21)

Sources de départ : `sources-existantes/voice/src-voice-screen` (Voice Screen BUILD9 du 14/11/2026,
bâti sur le code de Voice BUILD38). Référence : le bundle installé sur le Dwarf le 23/12/2026,
`VOICESCREEN_BUILD21_AARCH64_20261129`. Résultat : `voice/sources`, étiqueté BUILD22.

Méthode : la même que pour MFX. Le binaire installé tourne sous qemu sur un banc (`voice/bench`) à côté
du binaire reconstruit, avec le même scénario ; on compare le son, les deux écrans, tout ce qui part
vers le Dwarf (LED, libellés, valeurs, popups, demandes de port, MIDI) avec l'instant de chaque message,
chaque bande d'image envoyée, les sorties de contrôle, le fichier des favoris et l'état du pedalboard.
Quand le banc ne suffisait pas à trancher, le code machine du B21 a été lu (`voice/re`).

## Ce que le B21 avait de plus que le B9

Retrouvé en comparant, puis recodé :

1. **Écrans redessinés** comme ceux de MFX : trois cellules d'encodeur en haut, deux pieds en bas,
   trois lignes qui défilent et une quatrième fixe (la dose de l'effet en page 1, le volume en page 2).
   Plus d'icônes. Textes en anglais (GRID au lieu de GRILLE, FAVORITE, KEEP ?, LETTER…).
2. **LED à une seule couleur** : vert = actif, bleu = tempo, rouge = coupé (et NO HOWL quand il coupe).
   Plus de jaune, magenta, cyan ni blanc. NAV reste vert.
3. **Plus de popup de numéro de build** au démarrage.
4. **NAV agit au relâchement** : relâché tout de suite, effet suivant ; après 0,8 s, effet précédent
   (ou le tap sur DELAY) ; la cellule du pied affiche PREV et se remplit. **Tenu 2 s : les favoris**
   s'ouvrent sur la page 1 (liste FAV n/N, NEXT / GO, PLAYING sur celui qui joue). NAV court = suivant,
   NAV long = précédent, VALIDATE = y aller, NAV tenu 2 s = sortir, 12 s sans geste = la liste se ferme.
   Un emplacement nommé depuis la page web mais vide figure dans la liste (EMPTY) et VALIDATE y
   enregistre le son en cours (SAVE).
5. **Niveau par son** : une table de 73 gains (de −4,5 à +3,2 dB) appliquée au volume quand un son de
   la liste est choisi. MANUAL et les favoris n'en reçoivent pas.
6. **Les réglages retouchés survivent au redémarrage** : au chargement d'un pedalboard, le numéro du
   son est repris mais ce sont les potentiomètres enregistrés qui font le son. Avant, le son de la
   liste réinstallait ses propres valeurs à chaque démarrage. C'est vraisemblablement la correction
   du défaut signalé (« j'enlève double, harmony, et quand je rallume ça revient ») ; à confirmer sur
   la machine.
7. **Les interrupteurs de la page web suivent l'état réel** : deux fois par seconde, les sept
   interrupteurs d'effet et FX sont remis d'accord avec ce qui joue.
8. **Retour vers le MC6** (BUILD19) : un interrupteur par effet du cycle et un pour FX, mêmes messages
   que MFX (`mc6-feedback.h`, partagé).
9. **Nom de page** affiché une seconde à l'apparition (`pn_show`, `pn1_*`, `pn2_*`), comme MFX.
10. **Favoris hors du bundle** : le fichier va dans `/data/remy/voice-screen-slots.bin` ; l'ancien
    emplacement (à côté du bundle) est encore lu s'il n'y a rien au nouveau. Une réinstallation
    n'efface donc plus les favoris.
11. **Une image part entière ou attend** : le B9 envoyait les bandes au fil du budget, ce qui se voyait
    comme un balayage ; le B21 calcule d'abord le prix de tout ce qui a changé.
12. 45 ports en fin de liste (129 → 174) : `pn_show`, `pn1_0..15`, `pn2_0..15`, `mc_midi`, `mc_ch`,
    `mc_double` … `mc_reverb`, `mc_fx`, `mc_test`, `mc_diag`. Aucun port existant n'a changé.

Le traitement du son lui-même (tranche, effets, programmes, anti-larsen) n'a pas changé entre B9 et
B21, à la table de niveaux près.

## Vérifié contre le B21 (23/12/2026)

`bench/all.sh`, sur le binaire construit par `make` (dépouillé, celui qui est livré) : 56 passages,
51 scénarios en mono puis 5 en stéréo.

| Comparé au B21 | Résultat |
|---|---|
| Son | au plus 1,1e-6 d'écart en mono, 1,4e-6 en stéréo (arrondi) ; nul sur la plupart des scénarios |
| Les deux écrans, pixel par pixel, à chaque relevé | 1230 relevés, tous identiques |
| Messages vers le Dwarf (LED, libellés, valeurs, popups, demandes de port, MIDI), avec leur instant | 172 950 lignes, identiques |
| Bandes d'image envoyées (instant, position, taille) | 5 904, identiques |
| Sorties de contrôle, bloc par bloc (19 sorties) | identiques |
| Fichier des favoris | identique à l'octet ; relu depuis `/data/remy` et depuis l'ancien emplacement |
| État du pedalboard | identique ; chaque build relit celui de l'autre |

Les scénarios : galeries des deux pages (`gen_gal.py`, `gen_g2.py`, `gen_g3.py`), favoris au pied
(`gen_fav*.py`), noms de page (`gen_pn.py`), tout adressé sans écran (`gen_hm.py`), durées d'appui
(`gen_t.py`), MC6 (`gen_mc.py`), programmes (`pg*.txt`), larsen provoqué (`gen_hw.py`), 16 jeux de
réglages tirés au hasard (`mkrand.py`) et 12 sessions de gestes tirés au hasard (`gen_fz.py`).

Après ce passage, une retouche (le nom de page ne s'affiche jamais quand « show » est coupé) a été
vérifiée sur six scénarios seulement (`pn1`, `pn2`, `fz2`, `fz7`, `fz12`, `gal1`) : identiques.

`make check` : 172 contrôles dans le code et dans les deux descripteurs. `make test` : 27 contrôles du
cadre des pages (deux mutations détectées). `check_abi.sh` : aarch64, libc seule, GLIBC 2.17 au plus.

## Correction du banc, et batterie refaite (23/12/2026, pendant TRIO)

Le banc annonçait des contrôles qui ne savent afficher que LED, libellé et valeur (`caps = 7`). Voice
n'écrit que ce qu'un contrôle annonce : **les unités et les jauges n'étaient donc ni émises ni comparées**,
contrairement à ce que dit la liste plus haut. Le banc annonce maintenant 0, comme le Dwarf (« tout » ;
`CAPS=` pour autre chose). Batterie complète refaite sur le bundle bâti par `make` (BUILD22, celui livré,
correction de l'onglet du nom comprise) : **56 scénarios, tous identiques au B21** — 1 230 écrans,
220 246 messages avec leur instant (dont 8 451 unités et 6 821 jauges), 5 904 bandes envoyées, les 19
sorties ; pire écart de son 1,4e-6. Fichier des favoris et état : identiques, lecture croisée identique.
Aucun écart nouveau n'est apparu.

## Ce qui est reproduit sans être compris, ou qui ressemble à un défaut du B21

À trancher avec Rémy ; le code les signale par un commentaire.

1. **Repère de niveau du GATE** (page 2) : le trait qui montre le niveau de la voix court sur une
   échelle plus longue (x = 37 à 86) que la jauge du seuil (x = 54 à 86). Les deux ne coïncident qu'en
   haut de course : régler le seuil « juste à droite du trait » ne correspond donc pas exactement.
   Ça ressemble à un reste de l'ancienne mise en page. Reproduit tel quel (`VS_TICK_X0`, `VS_TICK_RUN`).
2. **Cadence après NAV** : pendant 0,3 s après un changement d'effet, la page 1 n'est redessinée que
   toutes les 0,12 s. C'est le reste de l'ancien glissement entre effets, qui n'existe plus. Reproduit
   (`vs_calm`), sans utilité connue.
3. **Liste de favoris vidée pendant qu'elle est ouverte** (depuis la page web) : l'écran affiche
   « FAV 1/0 » et le pied droit dit SAVE ; VALIDATE enregistrerait alors dans l'emplacement qui était
   pointé. Reproduit ; fermer la liste dans ce cas serait plus sain.
4. Le binaire du B21 contient encore le texte « BUILD 11 » et le code du popup de démarrage, mais rien
   ne l'arme. Je ne l'ai pas recopié.

## Écarts connus avec le B21

- Le binaire n'est pas identique instruction pour instruction : l'identité est celle du comportement
  mesuré. Le son diffère au plus de quelques 1e-7 (arrondi du dernier bit), 1,4e-6 en stéréo sur un
  scénario.
- Le retour MC6 utilise le module de MFX au lieu du code propre au B21 : mêmes messages aux mêmes
  instants sur les scénarios du banc.

## Ce qui n'a pas été fait

- **Rien n'a été essayé sur le Dwarf.**
- **Voice sans écran** (`voice.lv2`, BUILD38) : toujours installé, non reconstruit. Les sources
  retrouvées sont postérieures de peu à ce build (recompilées, elles ne redonnent pas son code à
  l'octet). À faire seulement s'il sert encore.
- `stage-kit.h` (cellules du haut, pieds du bas, jauges, messages) reprend ce que `mfx-stage.h` fait
  de son côté pour MFX. MFX devrait s'en servir aussi ; je ne l'ai pas touché pour ne pas rouvrir un
  plugin livré et pas encore essayé.
- Pas de test unitaire des gestes (NAV, favoris) : ils vivent dans `run()`. Le banc les couvre, par
  scénarios et par sessions aléatoires.

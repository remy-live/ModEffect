# Balance — journal

Plugin neuf (24/12/2026), demandé par Rémy : une page de niveaux à mettre en sous-page, sans footswitch.

## BUILD1 (24/12/2026)

- **Ce que c'est** : trois voies qui traversent sans être touchées (GUITAR, VOICE, MIX : `in N → out N`,
  échantillon pour échantillon), mesurées et dessinées. La ligne `VOX-GTR` est la balance : de combien la
  voix est au-dessus de la guitare.
- **NOW** : RMS sur un tiers de seconde, crête tenue deux secondes puis qui retombe (20 dB/s).
  **SONG** : depuis le dernier RESET, moyenne RMS de ce qui a été joué — les silences n'entrent pas dans
  la moyenne (un bloc sous −50 dB ne compte pas) — et la plus haute crête ; le temps écoulé s'affiche.
- **OVER** : un échantillon a atteint 1,0 sur une voie depuis le RESET ; le nom de la voie s'allume, et
  OVER en bas à droite. Sur MIX c'est le convertisseur qui sature ; sur les deux autres, seulement un
  niveau très haut à cet endroit de la chaîne.
- **Encodeurs** (ils ne font que tourner) : 1 = le réglage (VIEW, TARGET), 2 = sa valeur, 3 = RESET, dans
  un sens ou dans l'autre. TARGET est une ligne pointillée en travers des trois barres (−30 à −6 dB).
- **Ports** : 17. VIEW, TARGET et RESET existent aussi comme ports ; quand un encodeur change un réglage,
  le plugin demande à l'hôte de déplacer le port (il se retrouve donc dans le pedalboard).
- **Communs** : `sub-page.h` (écran dessiné envoyé par bandes, « une image part entière ou attend »,
  encodeurs lus au cran, réglage à deux écrivains) et `sub-math.h` (log, exp, sin/cos, racine : le binaire
  ne lie que la libc), partagés à l'identique avec Anti-Larsen ; le kit (`stage-kit.h`, `remy-ui.h`) est
  celui de TRIO. `tools/check_shared.sh` remarque une copie retouchée seule.

Vérifié (`make test`, sous sanitizers, 882 contrôles dont les bandes d'image) : les mathématiques contre la
libm ; un sinus à −18 dB RMS se lit −18,0 à 0,1 près, sa crête 3 dB au-dessus ; SONG ignore les silences
et fait la moyenne des puissances ; OVER et les trois façons de faire RESET ; les encodeurs et l'écho des
ports ; l'image (barres, OVER, RESET) ; caché, rien n'est envoyé ; les trois voies ressortent identiques.
Le binaire se charge et tourne sous qemu-aarch64 ; le descripteur se lit avec lilv.

**Ce qui n'est pas fait ou pas vérifié**
- Rien n'a été essayé sur le Dwarf. En particulier : qu'un écran dessiné en sous-page 2 ou 3 se montre
  et se cache bien.
- Pas d'interface web à lui (pas de modgui) : mod-ui lui donne sa pédale par défaut et son panneau de
  réglages standard, d'où s'assignent l'écran et les trois encodeurs. À habiller quand il aura fait ses
  preuves.
- Pas d'onglet « nom de page » (les ports `pn_*` des autres plugins).
- C'est du RMS simple en dB sous la pleine échelle **dans** le Dwarf, pas des LUFS, et pas le niveau
  dans la salle. Les noms GTR / VOX / MIX sont fixes.
- Rémy avait refusé des jauges de saturation DANS le Finisher ; ici OVER est l'objet de la page. À lui
  de dire si ça lui va.

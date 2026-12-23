# TUNER ECRAN BUILD7 — l'accordeur en plein écran

Marque : `BUILD_TAG=TUNERECRAN_BUILD7_AARCH64_20261114`

Plugin À PART : URI `http://moddevices.com/plugins/remy/dwarf-tuner-screen`,
bundle `dwarf-tuner-screen.lv2`. L'accordeur actuel (`dwarf-tuner.lv2`) reste
installé à côté, ses pedalboards ne bougent pas. Les 17 ports de la v19, plus Mode et Cut à la fin.

## L'écran

BUILD2 : le stroboscope est remplacé par une AIGUILLE QUI A UNE MASSE
(maquette J, amortie sans rebond). Les mesures ne sautent plus à l'écran.

- En haut : les six cordes, la corde visée en inverse (mode corde à corde),
  ou AUTO / badge MUTE / l'entrée (mode auto).
- Au centre : la note en gros, octave et dièse à côté ; l'écart en cents du
  côté de l'erreur. Le chiffre suit l'AIGUILLE, pas la mesure brute. Au-delà
  d'un demi-ton : `--` ou `++`.
- En bas : échelle −50…+50 sur toute la largeur. Au pincement l'aiguille part
  du repos à gauche et glisse vers la note ; au silence elle y retombe, creuse.
- Juste : l'aiguille se gare dans la case au centre de l'échelle (±5 cents),
  la case se remplit et `[A]` se referme. Le fond de l'écran ne change plus
  jamais : l'inversion du BUILD2 arrivait par bandes, elle est supprimée.
- Le rebond de la maquette K : `TSC_NEEDLE_ZETA` à 0,55 dans tuner_screen.h.
- Muté : cadre fin autour de l'écran. La diode ne change pas (blanc / jaune /
  vert / rouge, allumée seulement si muté).
- Pied posé : le bandeau annonce ce que fera le lâcher (LACHE: CORDE A,
  LACHE: MODE CORDES, LACHE: RIEN). Rien n'est annoncé dans la zone courte
  (le reproche de la v15), le mute se nomme après coup : SON COUPE / LE SON
  PASSE, 1,2 s dans le bandeau. Même chose pour MODE AUTO, CORDE E…
- Tant que l'écran dessiné est affiché, les libellés texte ne sont plus
  envoyés ; ils repartent tout seuls quand on quitte le widget.

Les rendus du banc sont dans `rendus/` (planche.png).

## BUILD7 : on voit ce que font les encodeurs, et cinq présentations

- A l'apparition du widget TUNER HAUT, un bandeau « TUNER BUILD 7 » s'affiche
  2 secondes. S'il n'apparaît pas, c'est l'ANCIEN binaire qui tourne encore :
  redémarrer le Dwarf (restart mod-ui ne recharge pas toujours le .so).
- Tourner « Mode » ou « Cut » affiche un bandeau en travers du widget
  (MODE AUTO, MODE 6 CORDES, CORDE A, SON COUPE, LE SON PASSE).
- Le mode en cours est écrit en permanence dans un coin : AUTO ou C:A (corde
  visée). MUTE s'affiche à côté quand le son est coupé.
- Une pedalboard sauvée avec Mode sur « 6 strings » ou Cut sur ON revient
  dans cet état (avant, la valeur sauvée n'était appliquée qu'au premier
  changement).
- Le réglage « Look » choisit la présentation du widget TUNER HAUT :
  Arrows (grande note + chevrons), Needle (aiguille, par défaut), Strobe
  (bandeau rayé), Numbers (écart en gros), Note only (grande note seule).
  Le plein écran TUNER ECRAN garde l'aiguille.

## BUILD6 : TUNER HAUT recentré, et deux réglages pour les encodeurs

- TUNER HAUT : tout est remonté. Les 4 dernières lignes de la zone restent
  vides, l'aiguille ne touche plus le cadre du Dwarf (photo du 14/11).
- Deux ports ajoutés EN FIN de liste (19 ports, les pedalboards existantes
  ne bougent pas), à assigner à tes deux encodeurs :
  - « Mode » : Auto / 6 strings / E low / A / D / G / B / E high. Un cran =
    un mode. En corde seule, la lettre visée s'affiche tant que rien ne sonne.
  - « Cut » : coupe ou rend le son (tourner ou cliquer bascule). Un badge
    MUTE s'affiche dans le widget.
  Les deux n'agissent que quand ils CHANGENT : le footswitch, s'il est
  assigné, peut toujours changer le mode et muter de son côté.

## BUILD5 : deux widgets, et le 6 cordes revu

Le plugin déclare maintenant DEUX widgets :
- « TUNER ECRAN » : le plein écran, comme avant.
- « TUNER HAUT » : seulement le haut de l'écran (les trois colonnes au-dessus
  des encodeurs). La ligne des footswitches en bas reste celle du Dwarf, donc
  tes autres switches gardent leurs libellés. L'accordeur y est toujours
  actif : aucun switch à lui assigner, le son passe. Note + écart + aiguille
  et sa case ; un accord gratté fait apparaître six petites barres.
  La taille exacte de cette zone est donnée par le Dwarf : le dessin s'y
  adapte (essayé au banc en 126x38 et 120x30).

Mode 6 cordes :
- En mode AUTO, un accord gratté est repéré tout seul (au moins trois des
  cordes mi grave / la / ré / sol pendant 0,3 s) : les six barres arrivent,
  et l'aiguille revient dès qu'il ne reste qu'une corde.
- Le mode 6 CORDES forcé existe toujours : appui long, AUTO -> CORDE A
  CORDE -> 6 CORDES -> AUTO.
- Si et mi aigu : écoutés aussi une octave plus haut, et affichés dès que
  l'accord est reconnu, au lieu d'être refusés quand les graves sont forts.
  LIMITE : au banc, avec des graves très riches en harmoniques, leur VALEUR
  reste tirée vers celle du mi grave / du la. Pour régler ça sur du vrai, il
  me faut un enregistrement de ta guitare (voir le message).
- Accordage standard uniquement. Diode : verte si toutes les cordes entendues
  sont justes. Sans écran dessiné : un signe par corde (`-` `+` `=` `.`).

## Aussi dans ce build

La correction du pic de CPU de la v20 n'était pas dans les sources v19 :
elle est REFAITE ici (fonction de différence découpée sur plusieurs blocs,
boucle à quatre accumulateurs vectorisée NEON). Mesuré par bloc :
p99 à 128 échantillons 5,4 % → 0,4 %, à 64 échantillons 9,5 % → 1,4 %.

Bancs : banc d'origine au vert (précision 0,09 cent), banc d'écran
42 vérifications, 0 échec (dont : aiguille jamais plus de 10 px
d'une image à l'autre), ASan/UBSan propres. ABI : libc seule, GLIBC_2.17.

## Installation (Mac)

    tar xzf TUNERECRAN_BUILD7.tar.gz
    grep -ao 'TUNERECRAN_BUILD7_AARCH64_20261114' dwarf-tuner-screen.lv2/dwarf-tuner-screen.so
    COPYFILE_DISABLE=1 tar czf - dwarf-tuner-screen.lv2 | ssh root@192.168.51.1 'rm -rf /root/.lv2/dwarf-tuner-screen.lv2 && tar xzf - -C /root/.lv2'
    ssh root@192.168.51.1 'systemctl restart mod-ui'

Puis Cmd+Maj+R dans le navigateur, ajouter « Tuner Ecran », assigner Tuner
à un footswitch (momentané), et choisir le widget « TUNER ECRAN » en plein
écran sur la page, comme pour TRIO ECRAN.

# Anti-Larsen — journal

Plugin neuf (24/12/2026), demandé par Rémy : un anti-larsen, à mettre en sous-page, sans footswitch.

## BUILD1 (24/12/2026)

- **Ce que c'est** : deux voies indépendantes, à placer tout au bout de la chaîne. Chacune écoute ce
  qu'elle envoie ; quand un larsen part, une coupe étroite se pose dessus toute seule (−6 dB, largeur
  f/30, jamais moins de 8 Hz) ; s'il continue elle se creuse par pas de 3 dB jusqu'à DEPTH, puis
  s'élargit (deux fois au plus). Six coupes par voie ; la septième prend la place de la plus ancienne.
  **Sans coupe en place, le son traverse sans qu'un échantillon change.** Pas de latence.
- **Ce qui fait un larsen** (toutes les 1024 échantillons, FFT de 2048 sous fenêtre de Hann, entre 60 Hz
  et 10 kHz) : la raie la plus forte, si elle est assez forte et dépasse nettement le reste du spectre,
  si elle n'a pas d'harmoniques et n'est l'harmonique de personne (2f, 3f, f/2, f/3 — le 3f jugé 12 dB
  moins sévèrement, parce qu'un ampli qui écrête en fabrique un), si elle reste sur la même fréquence
  et si elle ne faiblit pas pendant toute la durée d'observation. SENS (1 prudent … 5 rapide) règle la
  durée (16 à 4 analyses, soit 340 à 85 ms à 48 kHz) et la sévérité de chaque critère ; SENS OFF garde
  les coupes et n'attrape plus rien.
- **HOLD** : LOCK (défaut) garde une coupe jusqu'à CLEAR ; sinon elle est relâchée après 5, 10, 20 ou
  40 s sans larsen, en remontant de 3 dB par seconde.
- **Encodeurs** : 1 = le réglage (SENS, DEPTH, HOLD), 2 = sa valeur, 3 = CLEAR dans un sens ou l'autre.
- **Écran** : un axe de fréquences par voie (60 Hz à 10 kHz, repères à 100 Hz, 1 k, 10 k), chaque coupe
  y pend, d'autant plus longue qu'elle est profonde ; en bas le nombre de coupes, la dernière attrapée
  (fréquence, profondeur) et HOWL allumé pendant une seconde après une prise, avec le numéro de la voie.
- **Ports** : 13. Mêmes communs que Balance (`sub-page.h`, `sub-math.h`, le kit de TRIO).

Vérifié (`make test`, sous sanitizers, 199 contrôles) avec une **salle simulée** : ce qui sort du plugin
revient dans son entrée après 10 ms, à travers une résonance, plus fort qu'il n'est parti, avec un ampli
qui écrête en douceur. Cinq salles (180, 1000, 3150 Hz ; gain de boucle 1,06 à 2,5), SENS 1, 3 et 5 :
laissée seule chaque salle hurle (plus de −12 dB) ; avec le plugin elle retombe à son souffle (moins de
−50 dB) et une coupe est sur la résonance. Ce qui n'est pas un larsen — notes pincées qui s'éteignent,
voyelle tenue avec ses harmoniques (avec et sans vibrato), souffle — : aucune coupe, SENS 1 à 5, 20 s
chacun, et pas un échantillon changé. Un sinus pur est trouvé au hertz près (110 Hz à 6 kHz) et ressort
au moins 17 dB plus bas ; une octave plus haut rien n'est perdu. SENS OFF, DEPTH, HOLD, CLEAR, les
encodeurs, l'image. Charge mesurée sur la machine de build seulement (0,3 % du temps réel, deux voies,
douze coupes) ; le binaire se charge et tourne sous qemu-aarch64.

**Limites connues, à dire avant qu'il s'en serve sur scène**
- **Un sinus pur et tenu qui n'est pas un larsen est coupé aussi** : un sifflement, une flûte, une nappe
  de synthé sur une note, une note à harmoniques impairs seulement et très faibles. C'est le prix de la
  méthode. Parade : SENS plus bas, ou SENS OFF une fois la balance faite.
- **Tout est vérifié sur une salle simulée, rien dans une vraie** : ni sur le Dwarf, ni avec un vrai
  micro devant une vraie enceinte. Les seuils de SENS sont raisonnés, pas réglés à l'oreille.
- Une salle très au-delà de l'accrochage (gain de boucle 2,5 autour de 3 kHz : une dizaine de dents du
  peigne au-dessus de 1) dépasse six coupes : le plugin ne la tient pas. Aucun anti-larsen ne remplace
  de baisser le volume.
- Un larsen qui part très vite (gain de boucle très au-dessus de 1) sature avant d'être attrapé ; il
  l'est ensuite quand même dans les essais, grâce à la tolérance sur 3f, mais on l'entend une fraction
  de seconde.
- Une coupe qui se pose ou se creuse change ses coefficients d'un coup (pas de fondu) : inaudible dans
  les essais, pas vérifié à l'oreille.
- Pas d'interface web à lui, pas d'onglet « nom de page » (comme Balance).

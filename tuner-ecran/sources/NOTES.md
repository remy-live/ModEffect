# TUNER ECRAN (dwarf-tuner-screen) — BUILD18

Ce fichier garde plus bas le LISEZMOI du BUILD7, tel quel : il raconte pourquoi l'accordeur est fait comme
il est. Ce qui a changé depuis (BUILD8 à BUILD17, retrouvé dans le binaire installé ; voir
`../NOTES.md` pour la méthode) :

- **40 ports** : aux 19 du BUILD7 s'ajoutent, en fin de liste, `out2` (la seconde entrée ressort là, coupée
  avec la première ; IN 1 va sur Out), `enc_mute`, `enc_look`, `enc_mode` (les trois encodeurs de la page :
  un clic coupe ou rend le son, un cran change le look, un cran change le mode), `pn_show` et `pn1_0..15`
  (le nom de la page sur un onglet, une seconde).
- **La page entière** (`screen`) est celle de la charte : SOUND/MUTE | look | mode en haut, l'entrée et
  HOLD:MODE / HOLD:NEXT en bas, et les cinq looks au milieu (ARROWS, NEEDLE, STROBE, NUMBERS, NOTE).
  Tout est en anglais. Plus aucun numéro de build à l'écran.
- **Le bandeau** (`strip`) : plus de mot AUTO, plus de bannière de build à l'apparition, MUTE prend la
  place du repère de corde quand la hauteur ne laisse pas la place dessous (c'est le cas des 37 lignes
  que donne le Dwarf).
- **Écran texte** : un look qui change est nommé (« L STROBE ») sur le switch et sur les afficheurs des
  encodeurs. **LED** : rouge = son coupé, vert = coupé et juste, bleu = sonde ; plus de jaune ni de blanc.
- **Envoi des images** : une image part entière ou attend.

    make check     # ports, en-têtes partagés avec TRIO, étiquette de l'icône web
    make gui       # règles modgui
    make test      # test_tuner (le cœur, écran texte simulé) et scrbench (les deux écrans dessinés)
    make plugin    # compilation croisée aarch64, puis contrôle d'ABI
    make archive   # tuner-ecran.tar.gz

---

# LISEZMOI du BUILD7 (historique)

Accordeur LV2 pour MOD Dwarf. L'accord se lit dans le LIBELLÉ du footswitch.

## Avant de compiler

1. `lv2-hmi.h` est désormais le VRAI en-tête, pris dans le dépôt
   mod-audio/mod-host. La v1 plantait la pédale : ma reconstitution
   oubliait le champ `size` de la structure, tous les pointeurs de
   fonction étaient décalés de 8 octets.
2. `LV2_INC` dans le Makefile si les en-têtes LV2 ne sont pas sur le
   chemin par défaut.
3. Le binaire ne dépend **que de la libc**, et uniquement de symboles
   GLIBC_2.17. C'est indispensable : compilé avec `-lm`, il réclamait
   `pow@GLIBC_2.29` et `log2f@GLIBC_2.27`, que la glibc du Dwarf ne sait
   pas résoudre — le fichier était bien en place et la marque bonne, mais
   l'instanciation échouait avec « Error adding effect ». Le logarithme,
   le sinus et le cosinus sont écrits dans `tuner_core.c`, la porte de
   silence compare des carrés pour éviter la racine.
   `make abi` (ou `./check_abi.sh`) refuse tout binaire qui régresserait.

## Ordre des commandes

    make check     # ports : indices continus, symboles uniques, défauts dans les bornes
    make abi       # aucune dépendance à libm, aucun symbole au-delà de GLIBC_2.17
    make gui       # règles modgui mesurées : classes fixes, prises, poignée, sorties
    make test      # banc avec écran simulé
    make san       # même banc sous ASan/UBSan
    make plugin    # compilation croisée aarch64
    make install   # archive + ssh + restart + comparaison des marques de version

`make install` compare la marque `DWTUNER0019` des deux côtés. Si elles
diffèrent, tu déboguerais du code qui ne tourne pas.

**Avant toute réinstallation : supprimer le bloc de la pedalboard.**
En cas de blocage : `make unstick`.

## Interface web (modgui)

Le bundle porte désormais une pédale dessinée pour mod-ui, sans aucun
fichier image : `modgui.ttl` (renvoyé par le manifeste), et sous `modgui/`
le gabarit, la feuille de style et le script.

Ce qu'elle montre EN DIRECT sur la pedalboard : la note et son octave en
grand, une échelle de −50 à +50 cents avec la zone juste et une aiguille
qui glisse, l'écart en cents et la fréquence, le tout teinté jaune / vert
/ rouge exactement comme la diode du Dwarf, un badge MUTE quand le
switch tient l'accordeur, et un afficheur gris quand rien n'est entendu.
S'y ajoutent le cadran Ref A, la liste déroulante Look, l'interrupteur
Cut sound, et le footswitch de bypass avec son voyant.

Deux sorties de contrôle ont été ajoutées pour l'alimenter, en fin de
liste : 15 `muted` et 16 `note` (numéro MIDI de la note nommée). Elles
sont déclarées en `modgui:monitoredOutputs` à la syntaxe mesurée sur tuna
et shapes-demo : une liste de nœuds `[ lv2:symbol "..." ]`.

Règles mesurées appliquées, toutes vérifiées par `check_gui.py` :
- chaque élément porte une classe FIXE en plus de la classe `{{{cns}}}`,
  et la feuille de style ne vise que les classes fixes ;
- les prises suivent le balisage OFFICIEL de mod-ui (mod-input /
  mod-role / mod-port-symbol / div image) et sont enfants directs de la
  racine, sans toucher à left/right ;
- la poignée `mod-role="drag-handle"` est présente et SANS style ;
- la façade est en pointer-events:none, ses enfants en auto ;
- les éléments pilotés par le script ne revendiquent PAS
  `mod-role="input-control-port"` ;
- le panneau de réglages reste le panneau générique.

Le panneau de réglages n'est PAS refait : le générique convient à
17 ports, et les deux réglages LEGACY / ADVANCED y sont commentés.

## Ports (ordre figé, tout ajout futur va à la FIN)

    0 in       audio
    1 out      audio
    2 step     toggled + mod:preferMomentaryOnByDefault -> footswitch
    3 ref_a    415..466 Hz, défaut 440
    4 long_ms  150..900, défaut 400 : frontière court / moyen
    5 probe    0 accordeur, 1 jeu de caractères, 2 débit de libellés, 3 chronomètre
    6 cents    sortie
    7 freq     sortie
    8 style    0 flèches, 1 aiguille (défaut) : la lettre de la note glisse
    9 in2      audio, deuxième entrée
   10 source   contact : à chaque changement, IN 1 -> IN 2 -> BOTH
   11 sel      AFFICHAGE SEUL, ne commande rien (conservé : retirer un port
               casserait les pedalboards qui le référencent déjà)
   12 wheel    AFFICHAGE SEUL, de forme MOLETTE : à assigner à un encodeur
               pour la lecture complète
   13 mute_on  1 = le switch coupe le son pendant l'accordage (par défaut)
               0 = il marque toujours l'accordage et allume la diode, mais
               le son continue — pour s'accorder pendant que l'accord résonne

Le port 2 n'a **aucun** scalePoint : un port qui en a est repris par le
firmware, qui impose son propre format de libellé.

## Gestes du pied

Assignation : momentané de préférence. Ce n'est PAS forçable — la
propriété du descripteur n'est qu'une préférence, et rien n'empêche de la
changer. Le plugin s'en sort donc seul : si un appui dure plus de quatre
secondes, c'est qu'il n'y a pas de relâchement, le plugin le reconnaît,
affiche LATCH et traite désormais chaque changement comme un appui.

Un seul switch. Pendant que le pied est posé, le libellé annonce ce qui
se passera au relâchement — on ne vise plus une fenêtre, on lit et on
relâche. Rien ne part avant le relâchement.

| appui | libellé pendant l'appui | effet |
|---|---|---|
| < seuil | rien, l'aiguille reste | mute, nommé au relâchement |
| seuil .. 1 s | STRING | corde suivante (mode corde à corde seulement) |
| 1 s .. 2,5 s | MODE | bascule chromatique / corde à corde |
| > 2,5 s | CANCEL | rien du tout |

Le mute fonctionne dans LES DEUX modes : le son revient toujours du même
geste, sans avoir à savoir où l'on se trouve. En mode chromatique il n'y
a pas de zone STRING, donc un seul seuil et aucune zone morte.

Rien n'est annoncé dans la zone courte : un texte y apparaîtrait au début
de TOUT appui, longs compris, et annoncerait un mute qui ne vient pas. Le
mute se nomme une fois qu'il a eu lieu, au relâchement.

Après un changement de mode ou de corde, le libellé nomme le nouvel état
pendant une seconde — « AUTO », « STR E » — puis rend la place à
l'aiguille. C'est le remplaçant du plein écran, sans geler l'affichage.

### Diodes

La diode ne s'allume QUE si l'on est muté, c'est-à-dire exactement quand
on accorde. Le fait qu'elle soit allumée dit que le son est coupé, et sa
couleur est donc libre de porter l'accordage.

| diode | état |
|---|---|
| éteinte | le son passe |
| blanc | muté, rien d'entendu |
| jaune | trop grave |
| vert | juste |
| rouge | trop aigu |

Aucun clignotement, nulle part. Une diode qui clignote dans la vision
périphérique se lit comme une alarme et non comme une mesure, elle fatigue
en quelques secondes et elle attire l'œil précisément quand on voudrait le
laisser sur le manche. S'y ajoutait un défaut technique : chaque renvoi
réinitialise la phase du clignotement, qui n'avait donc jamais l'air net.

La diode répond à une seule question — monte, descends, ou tu y es. La
distance est le travail de l'écran, que l'aiguille et le stroboscope
portent bien mieux.

## Affichage

Sept caractères, note au centre, marqueurs qui poussent du côté de
l'erreur :

### Cinq styles, port « Look »

    Arrows      ---G>>-   la note au centre, les marqueurs poussent
    Needle      ---|-G-   la lettre glisse, repère fixe (défaut)
    Strobe      -=--=--   motif qui défile, immobile quand c'est juste
    Numbers     G   +12   la note et l'écart en clair
    Note only      G      la note seule

Le style Strobe défile d'autant plus vite qu'on est loin, ralentit quand
on approche et s'arrête net quand c'est juste — c'est le disque du
stroboscope, en sept caractères. Le port `style` d'origine est conservé
mais ignoré.

### Style 1, aiguille (défaut)

La lettre de la note EST l'aiguille, et un repère fixe marque la cible :
l'œil obtient les deux informations d'un coup, où tu es et où il faut
arriver. Sans le repère, la lettre glissait sur un champ vide sans rien
pour la situer.

    E--|---   très bas
    -E-|---
    --E|---   un peu bas
    >>[E]<<   juste : les crochets se referment sur la note
    ---|E--   un peu haut
    ---|-E-
    ---|--E   très haut
    ---|---   à l'écoute, rien d'entendu

Un nom à deux caractères (dièse, en mode chromatique) pousse toujours vers
l'extérieur et ne recouvre jamais le repère : `---|-G#`.

Tout le jeu de caractères du firmware passe (vérifié à la sonde 1), donc
les crochets et la barre verticale sont sûrs.

### Style 0, flèches

    >>>E<<<   juste (moins de 4 cents) : les flèches convergent
    ---E>--   trop haut, jusqu'à 12 cents
    ---E>>-   jusqu'à 30 cents
    ---E>>>   au-delà
    <<<E---   trop bas
    --   --   rien entendu, mode chromatique

Envoi plafonné à 20 par seconde. Le cache n'est plus oublié qu'une fois
toutes les 3 secondes : chaque renvoi d'un texte identique fait repeindre
le widget, c'était une cause de scintillement.

Stabilité de l'affichage : hystérésis sur les paliers (monter d'un cran
demande plus que d'en redescendre) et sur le nom de la note (il ne bascule
pas avant 62 cents). La LED suit le même palier que l'affichage, sinon
elle clignote pendant que le texte tient.

## Sondes (bouton Probe)

    1  jeu de caractères   « 01 o-o » : le caractère testé entre deux o.
                            Appui court = suivant. 36 candidats, dont
                            quatre octets Latin-1 pour voir ce qui sort.
    2  débit de libellés   « 30*... » : le point balaie quatre cases à la
                            cadence affichée. Appui court = cadence
                            suivante (5 à 100/s). Tu regardes à partir de
                            quand ça saccade.
    3  chronomètre         « P  340 » pendant l'appui, puis L/m/M en
                            alternance : dernier, minimum, maximum de la
                            session. Appui moyen = remise à zéro.
                            C'est ça qui donne la vraie valeur de long_ms.

## Détection

### Deux étages

L'étage GROSSIER dit QUELLE note : passe-haut, décimation, YIN sur fenêtre
adaptative, refus des fondamentales fantômes, détection d'attaque.

L'étage FIN dit DE COMBIEN on est loin, sur le principe du stroboscope
mécanique. Le signal est ramené en bande de base contre un oscillateur
local calé sur la note nommée, filtré par quatre pôles à 18 Hz, et on
mesure la vitesse à laquelle la phase résiduelle tourne. Cette vitesse EST
l'écart de fréquence. Tout ce qui est à plus de quelques hertz de la note
— une corde voisine, la caisse — a disparu avant même que la mesure
commence.

C'est une mesure de DÉRIVE dans le temps, non une longueur relevée à
chaque coup : d'où une lecture bien plus calme. Le stroboscope est amorcé
avec la valeur de l'étage grossier, donc il affine au lieu de converger
depuis rien.

Fenêtre d'analyse ADAPTATIVE : six cycles de la note suivie, et non un
nombre fixe d'échantillons. Une corde aiguë recevait beaucoup plus de
cycles qu'il n'en faut — lecture lente et brouillée par sa propre
extinction — pendant qu'une grave en avait à peine cinq, d'où sa
nervosité. Après une attaque, une fenêtre courte donne une réponse
approchée en 68 ms, puis elle s'élargit à la bonne taille.

Passe-haut Butterworth d'ordre 4 à 70 Hz — la résonance de caisse d'une
guitare acoustique est à peine une demi-octave sous le mi grave et noyait
les cordes aiguës faibles ; une pente douce n'en enlevait pas assez.
Passe-bas Butterworth d'ordre 4 à 1100 Hz, décimation vers ~12 kHz,
YIN sur 768 échantillons, puis affinage de la période sur un décalage
couvrant plusieurs périodes (l'erreur d'interpolation est divisée par le
nombre de périodes couvertes), médiane sur 5 mesures, lissage d'autant
plus lourd que la lecture est stable. Analyse toutes les 256 échantillons
décimés (~47 par seconde), porte de silence sur le RMS.

La recherche complète passe TOUJOURS en premier. Le suivi verrouillé
(plus ou moins quatre demi-tons autour de la note suivie) n'intervient
plus que pour départager une lecture dont l'algorithme n'est pas sûr.
En v6 il était prioritaire, et il piégeait : une fenêtre centrée sur un
La contient encore un multiple de la vraie période d'un mi, donc un
verrou erroné ne pouvait plus être quitté — c'est ce qui faisait lire A
au lieu de E sur la corde de mi aigu.

Correction des sous-multiples : une corde fine a une fondamentale faible,
donc la fonction de différence creuse aussi à deux fois, trois fois et
une fois et demie la vraie période, où tous les harmoniques pairs se
réalignent. Dès qu'un creux aussi bon existe à une période plus courte,
c'est la courte qui est la bonne. Le repliement est appliqué en cascade.

S'y ajoute une mesure de confiance : une trame dont l'algorithme n'est
pas sûr est rejetée plutôt que moyennée.

Coût : l'étage grossier ne tourne plus que toutes les 43 ms (il ne fait
que NOMMER la note, le stroboscope mesure), et le contrôle Goertzel des
fondamentales fantômes n'est lancé que si la note proposée diffère de
celle déjà verrouillée. Mesuré : 0,2 à 0,4 % d'un cœur x86 selon la
corde, le mi grave étant le plus cher (fenêtre la plus longue). Le
calcul est IDENTIQUE muté ou non — si le CPU monte à l'allumage, ce sont
l'écran, la diode et les sorties surveillées de l'interface web, pas la
détection.

Mesuré au banc, avec bruit ajouté : 0,10 cent d'erreur au pire sur un
balayage de plus ou moins 44 cents. Sur une note tenue la lecture tombe
exactement sur la fréquence de la note. Première lecture 68 à 89 ms après
le pincement, établie à 3 cents en 300 ms environ — le stroboscope est
plus calme et plus juste au repos, un peu plus lent à converger.
Sur une note tenue, 1 seul repaint du libellé en 3 secondes, y compris
posé pile sur un seuil ou à mi-chemin entre deux notes.
Coût mesuré : environ 1,2 % d'un cœur x86 à 48 kHz par blocs de 128 (la
recherche complète systématique coûte un peu plus que le verrou de la v6,
et le vaut largement).
Un si aigu trois fois plus faible qu'une résonance de caisse à 45 Hz est
trouvé sans erreur.

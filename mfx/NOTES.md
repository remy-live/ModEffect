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

## À faire

1. Ports 135..222 et descripteur. 2. MC6. 3. Lecture en niveau des switches non adressés.
4. Écran 1. 5. Écran 2 et ses switches. 6. Scènes et noms. 7. Miroir web. 8. Noms de page.
9. Son de chaque effet. 10. MFX Acoustic B32. 11. Tests, vérificateur, livraison.

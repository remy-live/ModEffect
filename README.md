# ModEffect — les effets de Rémy pour le MOD Dwarf

Reconstruction des sources perdues, plugin par plugin, contre les binaires installés.

| Dossier | Contenu |
|---|---|
| `installes-2026-12-23` | Les plugins tels qu'installés sur le Dwarf le 23/12/2026 : les références. |
| `sources-existantes` | Les dernières sources retrouvées des autres plugins (plus anciennes que l'installé). |
| `mfx` | MFX et MFX Acoustic (même code) : en cours de reconstruction, de B57 / B12 vers B77 / B32. |

Le Stage Looper est dans `remy-live/moddwarf`.

## mfx — état au 23/12/2026

- `mfx/sources` : sources B57. Compilées, elles redonnent le binaire B57 au banc
  (son identique au bit près, écrans et LEDs identiques).
- `mfx/reference` : les binaires B77 (MFX) et B32 (MFX Acoustic) à atteindre.
- `mfx/bench` : banc différentiel (`dbench.c` fait tourner un `.so` aarch64 sous qemu avec un
  scénario ; `cmp.py` compare son, écrans, LEDs, MIDI et demandes à l'hôte).
- Écart mesuré : 88 ports de plus (135 → 223), écran redessiné, son du drive modifié.

#!/bin/sh
# check_shared.sh : les en-têtes que Stage Whammy partage avec TRIO sont les mêmes fichiers, octet pour octet.
# Ils sont copiés, pas liés, pour que chaque dossier se compile seul ; ceci remarque une retouche faite dans
# une seule copie. Muet quand les sources de TRIO ne sont pas à côté.
here="$(cd "$(dirname "$0")/.." && pwd)"; other="$here/../../trio/sources/src"
[ -d "$other" ] || other="/home/claude/trior/work/src"
[ -d "$other" ] || { echo "check_shared : les sources de TRIO ne sont pas là, rien de comparé"; exit 0; }
bad=0
for f in remy-ui.h stage-fonts.h stage-kit.h alabs-hmi-widgets.h; do
  cmp -s "$here/src/$f" "$other/$f" || { echo "check_shared : src/$f diffère de celui de TRIO"; bad=1; }
done
[ $bad = 0 ] && echo "check_shared : les quatre en-têtes partagés avec TRIO sont identiques"
exit $bad

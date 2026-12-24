#!/bin/sh
# check_shared.sh : the kit's three headers are the board's, byte for byte (TRIO holds the originals)
here="$(cd "$(dirname "$0")" && pwd)"; ref="$here/../../trio/sources/src"
[ -d "$ref" ] || { echo "check_shared: no TRIO beside this plugin, nothing compared"; exit 0; }
rc=0
for f in remy-ui.h stage-fonts.h stage-kit.h; do
  cmp -s "$here/$f" "$ref/$f" || { echo "check_shared: $f is not TRIO's"; rc=1; }
done
[ $rc = 0 ] && echo "check_shared: the kit is TRIO's (3 headers)"
exit $rc

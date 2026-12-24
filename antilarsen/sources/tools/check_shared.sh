#!/bin/sh
# check_shared.sh : the headers this plugin shares are the same files, byte for byte — the kit with TRIO's,
# the sub-page headers with the other sub-page plugin's. They are copied, not linked, so that each folder
# builds alone; this notices a change made in one copy only. Silent about a neighbour that is not there.
here="$(cd "$(dirname "$0")/.." && pwd)"; bad=0
trio="$here/../trio/sources/src"; [ -d "$trio" ] || trio="/home/claude/trior/work/src"
if [ -d "$trio" ]; then
  for f in remy-ui.h stage-fonts.h stage-kit.h alabs-hmi-widgets.h; do
    cmp -s "$here/src/$f" "$trio/$f" || { echo "check_shared: src/$f differs from TRIO's"; bad=1; }
  done
else echo "check_shared: TRIO's sources are not here, the kit is not compared"; fi
for other in balance antilarsen; do
  d="$here/../$other/src"; [ -d "$d" ] && [ "$(cd "$d" && pwd)" != "$here/src" ] || continue
  for f in sub-page.h sub-math.h; do
    cmp -s "$here/src/$f" "$d/$f" || { echo "check_shared: src/$f differs from $other's"; bad=1; }
  done
done
[ $bad = 0 ] && echo "check_shared: the shared headers are identical"
exit $bad

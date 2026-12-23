#!/bin/sh
# check_shared.sh : the headers TRIO shares with Voice are the same files, byte for byte.
# They are copied, not linked, so that each plugin's folder builds on its own; this is what
# notices a change made in one copy only. Silent when Voice's sources are not beside ours.
here="$(cd "$(dirname "$0")/.." && pwd)"; other="$here/../../voice/sources/src"
[ -d "$other" ] || { echo "check_shared: Voice's sources are not here, nothing compared"; exit 0; }
bad=0
for f in remy-ui.h stage-fonts.h stage-kit.h alabs-hmi-widgets.h; do
  cmp -s "$here/src/$f" "$other/$f" || { echo "check_shared: src/$f differs from Voice's"; bad=1; }
done
for f in lv2-hmi.h control-input-port-change-request.h; do
  cmp -s "$here/src/lv2/$f" "$other/$f" || { echo "check_shared: src/lv2/$f differs from Voice's"; bad=1; }
done
[ $bad = 0 ] && echo "check_shared: the six headers shared with Voice are identical"
exit $bad

#!/bin/sh
# check_shared.sh : the headers Voice shares with MFX are the same files, byte for byte.
# They are copied, not linked, so that each plugin's folder builds on its own; this is what
# notices a change made in one copy only. Silent when MFX's sources are not beside ours.
here="$(cd "$(dirname "$0")/.." && pwd)"; other="$here/../../mfx/sources/src"
[ -d "$other" ] || { echo "check_shared: MFX's sources are not here, nothing compared"; exit 0; }
bad=0
for f in remy-ui.h stage-fonts.h mc6-feedback.h lv2-hmi.h alabs-hmi-widgets.h control-input-port-change-request.h; do
  cmp -s "$here/src/$f" "$other/$f" || { echo "check_shared: src/$f differs from MFX's"; bad=1; }
done
[ $bad = 0 ] && echo "check_shared: the six headers shared with MFX are identical"
exit $bad

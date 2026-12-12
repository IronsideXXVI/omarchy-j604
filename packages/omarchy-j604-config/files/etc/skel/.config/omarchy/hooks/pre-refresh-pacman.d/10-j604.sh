#!/bin/bash
# Preserve the [j604] repository priority above [omarchy] across channel switches.
set -euo pipefail

helper="/usr/lib/omarchy-j604/ensure-pacman-repo.sh"
[[ -x $helper ]] || exit 0

if [[ $EUID -eq 0 ]]; then
  exec "$helper"
else
  exec sudo "$helper"
fi

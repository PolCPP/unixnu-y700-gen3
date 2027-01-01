#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Quicker core calls, a plugin of Tablet Controls. install.sh puts it there, switched OFF: switch it on in the panel, under Plugins. Again with a newer package: only the files are new.
# Remove in the panel takes it away. Nothing else is touched, and no root is needed.
cd "$(dirname "$0")" || exit 1; : "${HOME:?}"; N="Core Calls"; A="$HOME/Library/Application Support/Tablet Controls/Add-ons"; T="$A/$N"
[ -d "${A%/Add-ons}/Parts" ] || { echo "Tablet Controls is not installed."; exit 1; }
if [ ! -f "$T/agent.plist" ]; then defaults read local.tablet-controls AddOnsOff 2>/dev/null | grep -qF "\"$N\"" || defaults write local.tablet-controls AddOnsOff -array-add "$N" || exit 1; fi
mkdir -p "$T" && cp core-calls "$T/core-calls.new" && chmod 755 "$T/core-calls.new" && mv -f "$T/core-calls.new" "$T/core-calls" && cp tile.plist "$T/tile.new" && mv -f "$T/tile.new" "$T/tile.plist" &&
cp agent.plist "$T/agent.new" && plutil -replace ProgramArguments.0 -string "$T/core-calls" "$T/agent.new" && mv -f "$T/agent.new" "$T/agent.plist" || { echo FAILED; exit 1; }
echo "Installed in $T. In the panel: Plugins, Quicker core calls. How it goes: \"$T/core-calls\" status"

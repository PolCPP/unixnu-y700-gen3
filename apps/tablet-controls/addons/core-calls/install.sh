#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Quicker core calls, a plugin of Tablet Controls. install.sh puts it there, switched on: it begins at the next login. Who switched it off in the panel, under Plugins, keeps it off.
# Again with a newer package: only the files are new. That also repairs the faulty agent.plist which this script wrote before 2027-01-01.
# Remove in the panel takes it away. Nothing else is touched, and no root is needed.
cd "$(dirname "$0")" || exit 1; : "${HOME:?}"; N="Core Calls"; A="$HOME/Library/Application Support/Tablet Controls/Add-ons"; T="$A/$N"
[ -d "${A%/Add-ons}/Parts" ] || { echo "Tablet Controls is not installed."; exit 1; }
# Not with plutil -replace: for an item of a list that puts the new one before the old one, and launchd then starts the program with a word it does not know.
job() { cp agent.plist "$1" && plutil -remove ProgramArguments "$1" && plutil -insert ProgramArguments -array "$1" && plutil -insert ProgramArguments.0 -string "$2" "$1" && [ "$(plutil -extract ProgramArguments raw "$1")" = 1 ] && [ "$(plutil -extract ProgramArguments.0 raw "$1")" = "$2" ]; }
mkdir -p "$T" && cp core-calls "$T/core-calls.new" && chmod 755 "$T/core-calls.new" && mv -f "$T/core-calls.new" "$T/core-calls" && cp tile.plist "$T/tile.new" && mv -f "$T/tile.new" "$T/tile.plist" &&
job "$T/agent.new" "$T/core-calls" && mv -f "$T/agent.new" "$T/agent.plist" || { echo FAILED; exit 1; }
if defaults read local.tablet-controls AddOnsOff 2>/dev/null | grep -qF "\"$N\""; then how="It is switched off in the panel and stays off until you switch it on there"; else how="It begins at the next login, or at once if you switch it off and on"; fi
echo "Installed in $T. $how: Plugins, Quicker core calls. How it goes: \"$T/core-calls\" status"

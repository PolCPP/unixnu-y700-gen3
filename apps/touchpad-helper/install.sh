#!/bin/sh
# Installs Touchpad Helper and starts it at every login. ./install.sh remove takes it away again.
cd "$(dirname "$0")" || exit 1
a="/Applications/Touchpad Helper.app"; p="$HOME/Library/LaunchAgents/local.touchpad-helper.plist"
launchctl bootout "gui/$(id -u)/local.touchpad-helper" 2>/dev/null
if [ "$1" = remove ]; then rm -rf "$a" "$p"; echo removed; exit; fi
rm -rf "$a" && cp -R "Touchpad Helper.app" "$a" && mkdir -p "$HOME/Library/LaunchAgents" && cp local.touchpad-helper.plist "$p" || exit 1
sleep 1; launchctl bootstrap "gui/$(id -u)" "$p" && echo installed

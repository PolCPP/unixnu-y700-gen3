#!/bin/sh
# Installs Touch Keyboard and starts it at every login. ./install.sh remove takes it away again.
# When one is installed already, update.sh changes it and keeps the old one.
cd "$(dirname "$0")" || exit 1
a="/Applications/Touch Keyboard.app"; p="$HOME/Library/LaunchAgents/local.touch-keyboard.plist"
[ "$1" = remove ] || [ ! -d "$a" ] || { [ ! -f "$p" ] && [ ! -f "$HOME/Library/Application Support/Tablet Controls/Parts/local.touch-keyboard.plist" ]; } || exec ./update.sh
launchctl bootout "gui/$(id -u)/local.touch-keyboard" 2>/dev/null
if [ "$1" = remove ]; then rm -rf "$a" "$p"; echo removed; exit; fi
rm -rf "$a" && cp -R "Touch Keyboard.app" "$a" && mkdir -p "$HOME/Library/LaunchAgents" && cp local.touch-keyboard.plist "$p" || exit 1
sleep 1; launchctl bootstrap "gui/$(id -u)" "$p" && echo installed

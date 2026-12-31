#!/bin/sh
# Installs Touchpad Helper: as an add-on of Tablet Controls when that is there, else by itself with a launch agent of its own.
# ./install.sh remove takes it away. What it replaces or removes goes to "Touchpad Helper (old)" in Application Support.
cd "$(dirname "$0")" || exit 1
: "${HOME:?}"
S="$HOME/Library/Application Support/Tablet Controls"; A=${APPS:-/Applications}; L="$HOME/Library/LaunchAgents"; J=local.touchpad-helper; G="gui/$(id -u)"
launchctl bootout "$G/$J" 2>/dev/null
n=0; while pgrep -x -U "$(id -u)" touchpad-helper >/dev/null; do [ $n -lt 125 ] || { echo "it does not stop"; exit 1; }; sleep 0.2; n=$((n + 1)); done
t="$HOME/Library/Application Support/Touchpad Helper (old)/$(date +%Y-%m-%d-%H%M%S)-$$"
for x in "$A/Touchpad Helper.app" "$S/Add-ons/Touchpad" "$L/$J.plist"; do [ ! -e "$x" ] || { mkdir -p "$t" && mv "$x" "$t/"; } || exit 1; done
[ "$1" != remove ] || { echo removed; exit; }
if [ -d "$S/Parts" ]; then T="$S/Add-ons/Touchpad"; P="$T/agent.plist"; mkdir -p "$T" && cp tile.plist "$T/" || exit 1; else T=$A; P="$L/$J.plist"; mkdir -p "$L"; fi
cp -R "Touchpad Helper.app" "$T/" && cp agent.plist "$P" && plutil -remove ProgramArguments "$P" && plutil -insert ProgramArguments -array "$P" && plutil -insert ProgramArguments.0 -string "$T/Touchpad Helper.app/Contents/MacOS/touchpad-helper" "$P" || exit 1
sleep 1; launchctl bootstrap "$G" "$P" && echo "Installed. Allow it under Privacy & Security: Input Monitoring and Accessibility."

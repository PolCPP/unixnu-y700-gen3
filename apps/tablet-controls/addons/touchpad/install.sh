#!/bin/sh
# Touchpad Helper, a plugin of Tablet Controls. Without Tablet Controls it runs by itself, with a launch agent of its own.
#   ./install.sh          installs it. Is it there already, its program stays exactly where and as it is, so its permissions stay; only the plugin's description is renewed
#   ./install.sh new      puts this package's program in place of the one that is there; macOS then asks for both permissions again
#   ./install.sh remove   takes it away
# Nothing is deleted: what goes away is moved to Removed in Tablet Controls' folder, or to "Touchpad Helper (old)" beside it.
cd "$(dirname "$0")" || exit 1
: "${HOME:?}"; W=$1; case $W in ""|new|remove) ;; *) echo "install.sh, or install.sh new, or install.sh remove"; exit 1;; esac
S="$HOME/Library/Application Support/Tablet Controls"; A=${APPS:-/Applications}; L="$HOME/Library/LaunchAgents"; J=local.touchpad-helper; G="gui/$(id -u)"; T="$S/Add-ons/Touchpad"; PKG="$PWD/Touchpad Helper.app"
core=; [ ! -d "$S/Parts" ] || core=1
path() { plutil -extract ProgramArguments.0 raw "$1" 2>/dev/null; }
hash() { codesign -dvvv "$1" 2>&1 | sed -n 's/^CDHash=//p'; }
stop() { launchctl bootout "$G/$J" 2>/dev/null; n=0; while pgrep -x -U "$(id -u)" touchpad-helper >/dev/null; do [ $n -lt 125 ] || { echo "it does not stop"; exit 1; }; sleep 0.2; n=$((n + 1)); done; }
begin() {
  if [ -n "$core" ] && defaults read local.tablet-controls AddOnsOff 2>/dev/null | grep -qw Touchpad; then echo "It is switched off in Tablet Controls. Switch it on there, under Plugins."; return 0; fi
  launchctl print "$G/$J" >/dev/null 2>&1 || launchctl bootstrap "$G" "$1" || { sleep 2; launchctl bootstrap "$G" "$1"; }
}
describe() { mkdir -p "$T" && cp tile.plist "$T/tile.new" && mv -f "$T/tile.new" "$T/tile.plist"; }
job() { cp agent.plist "$1" && plutil -remove ProgramArguments "$1" && plutil -insert ProgramArguments -array "$1" && plutil -insert ProgramArguments.0 -string "$2" "$1" && [ "$(plutil -extract ProgramArguments raw "$1")" = 1 ] && [ "$(path "$1")" = "$2" ]; }

now=; for f in "$T/agent.plist" "$L/$J.plist"; do [ -n "$now" ] || { [ -f "$f" ] && p=$(path "$f") && [ -x "$p" ] && now="${p%%.app/*}.app" && at=$f; }; done
if [ -n "$now" ] && [ -z "$W" ]; then
  [ "$(hash "$now")" = "$(hash "$PKG")" ] || echo "Another build of the program is installed. It stays, with its permissions; ./install.sh new would replace it."
  if [ "$at" = "$T/agent.plist" ]; then describe && begin "$at" && echo "It was installed already. Only its description is new; the program was not touched." && exit; echo FAILED; exit 1; fi
  if [ -n "$core" ]; then                                                 # it ran by itself until now; the same program, in the same place
    describe && job "$T/agent.new" "$(path "$at")" || exit 1
    stop; mkdir -p "$S/Removed/by-itself" && mv -f "$at" "$S/Removed/by-itself/" && mv "$T/agent.new" "$T/agent.plist" && begin "$T/agent.plist" || { echo FAILED; exit 1; }
    chflags hidden "$now"; echo "It is a plugin of Tablet Controls now, the same program in the same place. See Plugins there."; exit
  fi
  begin "$at" && echo "It is installed already, and runs."; exit
fi
stop
if [ -n "$core" ]; then t="$S/Removed"; else t="$HOME/Library/Application Support/Touchpad Helper (old)"; fi; t="$t/$(date +%Y-%m-%d-%H%M%S)-$$"
for x in "${now:-$A/Touchpad Helper.app}" "$T" "$L/$J.plist"; do [ ! -e "$x" ] || { mkdir -p "$t" && mv "$x" "$t/"; } || exit 1; done
[ "$W" != remove ] || { echo "Removed. It is kept in $t"; exit; }
if [ -n "$core" ]; then P="$T/agent.plist"; describe || exit 1; to=$T; else to=$A; P="$L/$J.plist"; mkdir -p "$L"; fi
cp -R "$PKG" "$to/" && job "$P" "$to/Touchpad Helper.app/Contents/MacOS/touchpad-helper" || exit 1
sleep 1; begin "$P" && echo "Installed. Allow it under Privacy & Security: Input Monitoring and Accessibility."

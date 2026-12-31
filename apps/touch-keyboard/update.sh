#!/bin/sh
# Puts a new Touch Keyboard.app in the place of the one that is installed, wherever its launch agent says that is; also when Tablet Controls starts it. Not as root.
#   ./update.sh        the old app is kept in "Touch Keyboard (old)" in Application Support
#   update.sh back     changes the two again; this script lies there too. Once more: the newer one again
# The launch agent, the settings and the hidden icon stay as they are. It deletes nothing, and when a step fails the app that was there runs again.
cd "$(dirname "$0")" || exit 1
[ "$(id -u)" != 0 ] || { echo "not as root"; exit 1; }
: "${HOME:?}"
N="Touch Keyboard.app"; J=local.touch-keyboard; G="gui/$(id -u)"; O="$HOME/Library/Application Support/Touch Keyboard (old)"
P="$HOME/Library/Application Support/Tablet Controls/Parts/$J.plist"; [ -f "$P" ] || P="$HOME/Library/LaunchAgents/$J.plist"
[ -f "$P" ] || { echo "No launch agent of the keyboard found; for a first installation use install.sh"; exit 1; }
at=$(plutil -extract ProgramArguments.0 raw "$P") && A=${at%/Contents/MacOS/touch-keyboard} && [ "$(basename "$A")" = "$N" ] && [ -d "$A" ] || { echo "$P names no $N that is there"; exit 1; }
case $1 in
  "") from="$PWD/$N"; how="cp -R";;
  back) from="$(cat "$O/last" 2>/dev/null)/$N"; how=mv;;
  *) echo "update.sh, or update.sh back"; exit 1;;
esac
hash() { codesign -dvvv "$1" 2>&1 | sed -n 's/^CDHash=//p'; }
[ -d "$from" ] && codesign --verify --strict "$from" && new=$(hash "$from") && [ -n "$new" ] || { echo "No good $N in $(dirname "$from"). Nothing was changed."; exit 1; }
[ "$new" != "$(hash "$A")" ] || { echo "This one is installed already. Nothing was changed."; exit 0; }

gone() { n=0; while pgrep -x -U "$(id -u)" touch-keyboard >/dev/null; do [ $n -lt 125 ] || return 1; sleep 0.2; n=$((n + 1)); done; }
stop() { launchctl bootout "$G/$J" 2>/dev/null; gone; }
start() { ! pgrep -x -U "$(id -u)" touch-keyboard >/dev/null || return 0; for w in 0 1 2 4; do sleep $w; launchctl bootstrap "$G" "$P" 2>/dev/null && return; done; return 1; }
runs() { n=0; while ! pgrep -x -U "$(id -u)" touch-keyboard >/dev/null; do [ $n -lt 50 ] || return 1; sleep 0.2; n=$((n + 1)); done; sleep "${WAIT:-3}"; pgrep -x -U "$(id -u)" touch-keyboard >/dev/null; }   # and still a little later
D="$O/$(date +%Y-%m-%d-%H%M%S)-$$"; mkdir -p "$D" || exit 1
fail() {
  trap - EXIT INT TERM HUP; echo "FAILED: $1"; stop
  if [ -d "$D/$N" ]; then
    if [ -e "$A" ]; then if [ "$how" = mv ]; then mv "$A" "$from"; else mkdir -p "$D/not used" && mv "$A" "$D/not used/"; fi; fi
    [ ! -e "$A" ] && mv "$D/$N" "$A" || echo "The app that was there is in $D. Put it back to $A by hand."
  fi
  rmdir "$D" 2>/dev/null
  start && echo "The app that was there runs again." || echo "The app that was there does not start; log out and in."
  exit 1
}
trap 'fail stopped' EXIT INT TERM HUP
stop || fail "the keyboard does not stop"
hidden=; ! ls -ldO "$A" | awk '{print $5}' | grep -q hidden || hidden=1
mv "$A" "$D/$N" || fail "keeping the old app"
$how "$from" "$A" && codesign --verify --strict "$A" || fail "putting the app in its place"
if [ -n "$hidden" ]; then chflags hidden "$A"; else chflags nohidden "$A"; fi || fail "hiding the app"
start || fail "launchd does not take it"
runs || fail "it does not stay running"
echo "$D" > "$O/last" && { [ "$PWD" -ef "$O" ] || cp update.sh "$O/update.sh"; } && chmod 755 "$O/update.sh" || fail "noting the way back"
trap - EXIT INT TERM HUP
echo "Installed and running: $A ($new)"
echo "The one that was there: $D"
echo "Way back: \"$O/update.sh\" back"
echo "macOS takes it for another program and keeps the old permission tied to the old one; switching it off and on there does not help. Remove the entry:"
echo "  tccutil reset Accessibility local.touch-keyboard; launchctl kickstart -k $G/$J"
echo "Then switch Touch Keyboard on once under System Settings, Privacy & Security, Accessibility (macOS 27: Device Control and Data Access)."

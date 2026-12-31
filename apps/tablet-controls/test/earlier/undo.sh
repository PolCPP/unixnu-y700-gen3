#!/bin/sh
# Brings back exactly what was there before install.sh: the old apps, their launch agents, their settings, the switches for charging and the cover. No root.
# Run it in Terminal on the tablet: "$HOME/Library/Application Support/Tablet Controls/undo.sh"
# It deletes nothing: the panel and its files are moved to "Tablet Controls (old)" beside the folder it was in.
undo() {
  : "${HOME:?}"; S="$HOME/Library/Application Support/Tablet Controls"; B="$S/Before"; A=${APPS:-/Applications}; L="$HOME/Library/LaunchAgents"; G="gui/$(id -u)"; bad=0
  [ -f "$B/complete" ] || { echo "nothing to undo: $B is not there or not complete"; return 1; }
  T="$HOME/Library/Application Support/Tablet Controls (old)/$(date +%Y-%m-%d-%H%M%S)-$$"; mkdir -p "$T" || return 1
  for j in local.tablet-controls local.touch-keyboard local.touchpad-helper local.pinlock.agent local.turnscreen.auto; do launchctl bootout "$G/$j" 2>/dev/null; done    # the panel first, it would start the others
  for p in tablet-controls touch-keyboard touchpad-helper turn-screen; do
    n=0; while pgrep -x -U "$(id -u)" $p >/dev/null && [ $n -lt 125 ]; do sleep 0.2; n=$((n + 1)); done
    [ $n -lt 125 ] || { echo "$p does not stop. Nothing was moved; try again, or log out and in."; return 1; }
  done
  back() { [ ! -d "$1" ] || { [ ! -e "$2" ] && mv "$1" "$2"; } || { echo "NOT moved back: $1"; bad=1; }; }
  back "$S/Parts/Touch Keyboard.app" "$A/Touch Keyboard.app"
  back "$S/Add-ons/Touchpad/Touchpad Helper.app" "$A/Touchpad Helper.app"
  back "$B/Turn Screen.app" "$A/Turn Screen.app"
  for a in "Touch Keyboard" "Touchpad Helper"; do [ ! -d "$A/$a.app" ] || chflags nohidden "$A/$a.app" || bad=1; done
  [ ! -f "$L/local.tablet-controls.plist" ] || mv "$L/local.tablet-controls.plist" "$T/" || bad=1
  for f in "$B"/LaunchAgents/*.plist; do [ ! -f "$f" ] || cp -p "$f" "$L/" || bad=1; done
  # The settings exactly as they were. An import only adds and changes, so a domain is emptied before it; then both are compared.
  same() { defaults export "$1" "$T/now.settings" && [ "$(plutil -convert xml1 -o - "$T/now.settings")" = "$(plutil -convert xml1 -o - "$2")" ]; }
  for d in local.touch-keyboard local.touchpad-helper local.turnscreen local.pinlock.settings; do
    if [ -f "$B/$d.settings" ]; then
      same $d "$B/$d.settings" || { defaults delete $d 2>/dev/null; defaults import $d "$B/$d.settings"; same $d "$B/$d.settings"; } || { echo "NOT as before: the settings $d, kept in $B/$d.settings"; bad=1; }
    else defaults delete $d 2>/dev/null; ! defaults read $d >/dev/null 2>&1 || { echo "NOT taken away: the settings $d"; bad=1; }; fi
  done
  while read -r name value; do [ "$(sysctl -n "$name" 2>/dev/null)" = "$value" ] || sysctl "$name=$value" >/dev/null || echo "not set back: $name=$value"; done < "$B/kernel"
  [ $bad = 0 ] || { echo "NOT finished. Everything kept is in $S"; return 1; }
  [ ! -d "$A/Tablet Controls.app" ] || mv "$A/Tablet Controls.app" "$T/" || mv "$A/Tablet Controls.app" "$T/" || echo "Tablet Controls.app could not be moved away. It does not run any more; put it in the Trash."
  defaults delete local.tablet-controls 2>/dev/null
  while read -r j; do launchctl print "$G/$j" >/dev/null 2>&1 || launchctl bootstrap "$G" "$L/$j.plist" || { sleep 2; launchctl bootstrap "$G" "$L/$j.plist"; } || { echo "not started: $j"; bad=1; }; done < "$B/loaded"
  [ $bad = 0 ] || echo "The old apps are back in their places, but not all of them run: log out and in."
  for x in Before Parts Add-ons/Touchpad check lock undo.sh; do [ ! -e "$S/$x" ] || mv "$S/$x" "$T/"; done
  rmdir "$S/Add-ons" "$S" 2>/dev/null                                  # stays when another add-on is in it
  echo "The old apps are back. The panel is kept in $T"
  return $bad
}
undo; exit $?

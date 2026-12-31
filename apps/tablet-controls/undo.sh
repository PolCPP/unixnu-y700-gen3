#!/bin/sh
# Brings back exactly what was there before install.sh: the old apps, their launch agents, their settings, the switches for charging and the cover. No root.
# Run it in Terminal on the tablet: "$HOME/Library/Application Support/Tablet Controls/undo.sh"
# It deletes nothing: the panel and its files are moved to "Tablet Controls (old)" beside the folder it was in.
# What was taken over is what lies in Before, whatever it is called; so this also undoes what an earlier install.sh took over as a plugin. Plugins that came later are stopped and kept.
undo() {
  : "${HOME:?}"; S="$HOME/Library/Application Support/Tablet Controls"; B="$S/Before"; A=${APPS:-/Applications}; L="$HOME/Library/LaunchAgents"; G="gui/$(id -u)"; bad=0
  [ -f "$B/complete" ] || { echo "nothing to undo: $B is not there or not complete"; return 1; }
  T="$HOME/Library/Application Support/Tablet Controls (old)/$(date +%Y-%m-%d-%H%M%S)-$$"; mkdir -p "$T" || return 1
  read2() { plutil -extract "$2" raw "$1" 2>/dev/null || plutil -extract "$2" raw "$1"; }
  ours() { case $1 in local.touch-keyboard|local.pinlock.agent|local.turnscreen.auto) return 0;; esac; return 1; }
  names="tablet-controls touch-keyboard turn-screen"; lost=
  launchctl bootout "$G/local.tablet-controls" 2>/dev/null               # the panel first, it would start the others
  for f in "$B"/LaunchAgents/*.plist "$S"/Add-ons/*/agent.plist; do
    [ -f "$f" ] || continue
    j=$(read2 "$f" Label) && p=$(read2 "$f" ProgramArguments.0) || { echo "cannot read $f. Nothing was moved; try again."; return 1; }
    launchctl bootout "$G/$j" 2>/dev/null; ours "$j" || names="$names ${p##*/}"
  done
  for j in local.touch-keyboard local.pinlock.agent local.turnscreen.auto; do launchctl bootout "$G/$j" 2>/dev/null; done
  for p in $names; do
    n=0; while pgrep -x -U "$(id -u)" "$p" >/dev/null && [ $n -lt 125 ]; do sleep 0.2; n=$((n + 1)); done
    [ $n -lt 125 ] || { echo "$p does not stop. Nothing was moved; try again, or log out and in."; return 1; }
  done
  back() { [ ! -d "$1" ] || { [ ! -e "$2" ] && mv "$1" "$2"; } || { echo "NOT moved back: $1"; bad=1; }; }
  back "$S/Parts/Touch Keyboard.app" "$A/Touch Keyboard.app"
  back "$B/Turn Screen.app" "$A/Turn Screen.app"
  [ ! -d "$A/Touch Keyboard.app" ] || chflags nohidden "$A/Touch Keyboard.app" || bad=1
  for f in "$B"/LaunchAgents/*.plist; do                                  # the others: their apps, when moved, are in Removed (the oldest is the one that was there) or in the plugin's folder
    [ -f "$f" ] || continue
    j=$(read2 "$f" Label) && p=$(read2 "$f" ProgramArguments.0) || { bad=1; continue; }
    ours "$j" && continue
    a="${p%%.app/*}.app"; for x in "$S"/Removed/*/"${a##*/}" "$S"/Removed/*/*/"${a##*/}" "$S"/Add-ons/*/"${a##*/}"; do [ -e "$a" ] || back "$x" "$a"; done
    if [ -d "$a" ]; then chflags nohidden "$a" || bad=1; else echo "not there any more, so not brought back: $a"; lost="$lost $j "; fi
  done
  [ ! -f "$L/local.tablet-controls.plist" ] || mv "$L/local.tablet-controls.plist" "$T/" || bad=1
  for f in "$B"/LaunchAgents/*.plist; do j=${f##*/}; case $lost in *" ${j%.plist} "*) continue;; esac; [ ! -f "$f" ] || cp -p "$f" "$L/" || bad=1; done
  # The settings exactly as they were. An import only adds and changes, so a domain is emptied before it; then both are compared.
  same() { defaults export "$1" "$T/now.settings" && [ "$(plutil -convert xml1 -o - "$T/now.settings")" = "$(plutil -convert xml1 -o - "$2")" ]; }
  domains="local.touch-keyboard local.turnscreen local.pinlock.settings"
  for f in "$B"/LaunchAgents/*.plist; do j=${f##*/}; j=${j%.plist}; [ ! -f "$f" ] || ours "$j" || domains="$domains $j"; done
  for d in $domains; do
    if [ -f "$B/$d.settings" ]; then
      same $d "$B/$d.settings" || { defaults delete $d 2>/dev/null; defaults import $d "$B/$d.settings"; same $d "$B/$d.settings"; } || { echo "NOT as before: the settings $d, kept in $B/$d.settings"; bad=1; }
    else defaults delete $d 2>/dev/null; ! defaults read $d >/dev/null 2>&1 || { echo "NOT taken away: the settings $d"; bad=1; }; fi
  done
  while read -r name value; do [ "$(sysctl -n "$name" 2>/dev/null)" = "$value" ] || sysctl "$name=$value" >/dev/null || echo "not set back: $name=$value"; done < "$B/kernel"
  [ $bad = 0 ] || { echo "NOT finished. Everything kept is in $S"; return 1; }
  [ ! -d "$A/Tablet Controls.app" ] || mv "$A/Tablet Controls.app" "$T/" || mv "$A/Tablet Controls.app" "$T/" || echo "Tablet Controls.app could not be moved away. It does not run any more; put it in the Trash."
  defaults delete local.tablet-controls 2>/dev/null
  while read -r j; do case $lost in *" $j "*) continue;; esac; launchctl print "$G/$j" >/dev/null 2>&1 || launchctl bootstrap "$G" "$L/$j.plist" || { sleep 2; launchctl bootstrap "$G" "$L/$j.plist"; } || { echo "not started: $j"; bad=1; }; done < "$B/loaded"
  [ $bad = 0 ] || echo "The old apps are back in their places, but not all of them run: log out and in."
  for f in "$S"/Add-ons/*/agent.plist; do                                 # what was a program of its own before is that again, not a plugin
    [ -f "$f" ] && j=$(read2 "$f" Label) && [ -f "$B/LaunchAgents/$j.plist" ] && mkdir -p "$T/Add-ons" && mv "${f%/agent.plist}" "$T/Add-ons/"
  done
  for x in Before Parts Removed check lock undo.sh; do [ ! -e "$S/$x" ] || mv "$S/$x" "$T/"; done
  rmdir "$S/Add-ons" "$S" 2>/dev/null || [ ! -d "$S/Add-ons" ] || echo "Your other plugins are kept in $S/Add-ons. They are stopped, and run again when Tablet Controls is installed again."
  echo "The old apps are back. The panel is kept in $T"
  return $bad
}
undo; exit $?

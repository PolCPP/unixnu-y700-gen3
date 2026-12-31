#!/bin/sh
# Installs Tablet Controls in place of the separate small apps. Run it on the tablet as the person who is logged in, not as root:  ./install.sh
# Touch Keyboard and Touchpad Helper stay where they are and are only hidden there, so macOS sees the same programs in the same places and their permissions stay.
#   ./install.sh move   puts them into Application Support instead; that is checked, and put back when macOS then refuses them something
# Run again later, it only changes the panel. If a step fails, everything is put back.
# It deletes nothing: old things go to Before, an old panel to "Tablet Controls (old)" in Application Support.
cd "$(dirname "$0")" || exit 1
[ "$(id -u)" != 0 ] || { echo "not as root"; exit 1; }
: "${HOME:?}"
K=$PWD; S="$HOME/Library/Application Support/Tablet Controls"; O="$HOME/Library/Application Support/Tablet Controls (old)"; B="$S/Before"; A=${APPS:-/Applications}; L="$HOME/Library/LaunchAgents"
G="gui/$(id -u)"; N="$A/Tablet Controls.app"; LOG=${LOG:-/tmp/touchpad-helper.log}
OLD="local.turnscreen.auto local.touch-keyboard local.touchpad-helper local.pinlock.agent"
MODE=${1:-stay}; case $MODE in move|stay) ;; *) echo "install.sh, or install.sh move"; exit 1;; esac
codesign --verify --strict "$K/Tablet Controls.app" || exit 1

# While the screen is locked no window comes and no program hears another. Asked of the kernel, so it also works from a remote login. "": not known.
screen() {
  all=$(ioreg -n Root -d1 -a 2>/dev/null) || return 0
  value() { printf %s "$all" | plutil -extract "$1" raw -o - - 2>/dev/null; }
  [ "$(value IOConsoleLocked)" != true ] || { echo locked; return 0; }
  i=0; while who=$(value IOConsoleUsers.$i.kCGSSessionUserIDKey) && [ -n "$who" ]; do
    if [ "$who" = "$(id -u)" ] && [ "$(value IOConsoleUsers.$i.kCGSSessionOnConsoleKey)" = true ]; then [ "$(value IOConsoleUsers.$i.CGSSessionScreenIsLocked)" = true ] && echo locked || echo open; return 0; fi
    i=$((i + 1))
  done
  [ $i = 0 ] || echo away
}
case $(screen) in
  locked) echo "The tablet's screen is locked. Unlock it and run this again. Nothing was changed."; exit 1;;
  away) echo "You are not logged in on the tablet's screen. Log in there and run this again. Nothing was changed."; exit 1;;
  "") echo "Could not find out whether the screen is locked. If it is, this will fail and put everything back.";;
esac

twice() { "$@" || "$@"; } >/dev/null 2>&1                            # for questions whose wrong "no" would be remembered
gone() { n=0; while pgrep -x -U "$(id -u)" "$1" >/dev/null; do [ $n -lt 125 ] || { echo "$1 does not stop"; return 1; }; sleep 0.2; n=$((n + 1)); done; }
start() { launchctl bootstrap "$G" "$1" || { sleep 2; launchctl bootstrap "$G" "$1"; }; }
aside() { t="$O/$(date +%Y-%m-%d-%H%M%S)-$$"; while [ -e "$t/$(basename "$1")" ]; do t="$t-"; done; mkdir -p "$t" && mv "$1" "$t/"; }
panel() {
  [ ! -e "$N" ] || { aside "$N" && kept="$t/Tablet Controls.app"; } || return 1
  cp -R "$K/Tablet Controls.app" "$N" && codesign --verify --strict "$N" && mkdir -p "$L" && cp "$K/local.tablet-controls.plist" "$L/" && cp "$K/undo.sh" "$S/undo.sh" && chmod 755 "$S/undo.sh"
}
# program PLIST PATH: names another program in a launchd file and looks whether it worked. Not with plutil -replace: for an item of a list that puts the new one before the old one.
program() {
  had=$(plutil -extract ProgramArguments raw "$1") && rest=$(plutil -extract ProgramArguments json -o - "$1" | sed 's/^\["[^"]*"//') &&
    plutil -remove ProgramArguments.0 "$1" && plutil -insert ProgramArguments.0 -string "$2" "$1" &&
    [ "$(plutil -extract ProgramArguments raw "$1")" = "$had" ] && [ "$(plutil -extract ProgramArguments.0 raw "$1")" = "$2" ] &&
    [ "$(plutil -extract ProgramArguments json -o - "$1" | sed 's/^\["[^"]*"//')" = "$rest" ]
}
# may PLIST: may the keyboard type? It says so itself in its log when it starts, and writes one only when asked to, so it runs a moment with that. 1, 0, or "" when it did not say.
may() {
  c="$S/check"; mkdir -p "$c" && chmod 700 "$c" && cp "$1" "$c/job.plist" && plutil -replace EnvironmentVariables -json '{"TOUCH_KEYBOARD_LOG":"1"}' "$c/job.plist" && plutil -replace StandardOutPath -string "$c/log" "$c/job.plist" &&
    : > "$c/log" && start "$c/job.plist" >&2 || return 1
  n=0; while ! grep -q "started trusted=" "$c/log" && [ $n -lt 40 ]; do sleep 0.25; n=$((n + 1)); done
  sed -n 's/.*started trusted=\([01]\).*/\1/p' "$c/log" | head -1
  launchctl bootout "$G/local.touch-keyboard" 2>/dev/null; gone touch-keyboard >&2 || return 1
  rm -f "$c/log" "$c/job.plist"; rmdir "$c"
}

if [ -f "$B/complete" ]; then
  launchctl bootout "$G/local.tablet-controls" 2>/dev/null
  kept=; gone tablet-controls && panel && start "$L/local.tablet-controls.plist" && echo "The panel is the new one. Nothing else was changed." && exit
  launchctl bootout "$G/local.tablet-controls" 2>/dev/null
  [ -z "$kept" ] || { [ ! -e "$N" ] || aside "$N"; [ -e "$N" ] || mv "$kept" "$N"; }
  start "$L/local.tablet-controls.plist" && echo "FAILED: the panel is the old one, as before." || echo "FAILED, and the panel does not run. Run this again; the old apps come back with \"$S/undo.sh\""
  exit 1
fi
if [ -e "$N" ]; then                                                    # left when undo.sh could not move it
  [ "$(plutil -extract CFBundleIdentifier raw "$N/Contents/Info.plist" 2>/dev/null)" = local.tablet-controls ] && aside "$N" || { echo "$N is there already, but not from this script"; exit 1; }
fi
[ ! -e "$B" ] || aside "$B" || exit 1                                   # a try that ended before it changed anything

# 1. What is there now, on the side
early() { trap - EXIT INT TERM HUP; echo "FAILED: could not keep what is there now. Nothing was changed."; [ ! -e "$B" ] || aside "$B"; rm -f "$S/undo.sh"; rmdir "$S/Parts" "$S/Add-ons" "$S" 2>/dev/null; exit 1; }
trap early EXIT INT TERM HUP
mkdir -p "$B/LaunchAgents" "$S/Parts" "$S/Add-ons" || early
: > "$B/loaded" && : > "$B/kernel" || early
for j in $OLD; do
  [ -f "$L/$j.plist" ] || continue
  cp -p "$L/$j.plist" "$B/LaunchAgents/" || early
  ! twice launchctl print "$G/$j" || echo $j >> "$B/loaded" || early
done
for d in local.touch-keyboard local.touchpad-helper local.turnscreen local.pinlock.settings; do ! twice defaults read $d || defaults export $d "$B/$d.settings" || early; done
for s in kern.tb321fu_charge_limit kern.tb321fu_charge_bypass kern.tb321fu_cover; do v=$(sysctl -n $s 2>/dev/null) && echo "$s $v" >> "$B/kernel"; done
cp undo.sh "$S/undo.sh" && chmod 755 "$S/undo.sh" && touch "$B/complete" || early

# 2. From here on a failure puts everything back
fail() { trap - EXIT INT TERM HUP; echo "FAILED: $1. Putting the old apps back."; "$S/undo.sh" || [ ! -f "$B/complete" ] || { echo "Once more:"; "$S/undo.sh"; }; exit 1; }
trap 'fail stopped' EXIT INT TERM HUP
for j in $OLD; do launchctl bootout "$G/$j" 2>/dev/null; done
for p in turn-screen touch-keyboard touchpad-helper; do gone $p || fail "$p"; done
typed=; [ ! -d "$A/Touch Keyboard.app" ] || [ ! -f "$L/local.touch-keyboard.plist" ] || typed=$(may "$L/local.touch-keyboard.plist") || fail "starting the keyboard to ask it"

# part APP FOLDER AGENT PLIST: hides the app or puts it into its folder; its own launch agent, with that place
part() {
  app=$1; folder=$2; job=$3; plist=$4
  [ -d "$A/$app.app" ] && [ -f "$L/$job.plist" ] || return 0
  mkdir -p "$folder" || return 1
  if [ "$MODE" = stay ]; then chflags hidden "$A/$app.app" && at="$A/$app.app"; else mv "$A/$app.app" "$folder/" && at="$folder/$app.app"; fi || return 1
  old=$(plutil -extract ProgramArguments.0 raw "$L/$job.plist") && cp "$L/$job.plist" "$plist" && program "$plist" "$at/${old##*.app/}" && [ -x "$at/${old##*.app/}" ] &&
    chmod 644 "$plist" && mv -f "$L/$job.plist" "$B/LaunchAgents/"
}
part "Touch Keyboard" "$S/Parts" local.touch-keyboard "$S/Parts/local.touch-keyboard.plist" || fail "Touch Keyboard"
part "Touchpad Helper" "$S/Add-ons/Touchpad" local.touchpad-helper "$S/Add-ons/Touchpad/agent.plist" || fail "Touchpad Helper"
[ ! -d "$S/Add-ons/Touchpad" ] || cp addons/touchpad/tile.plist "$S/Add-ons/Touchpad/" || fail "the touchpad's tile"
# PIN Lock stays where it is: its root helper takes some orders only from that place. Only its agent is now started by the panel.
[ ! -f "$L/local.pinlock.agent.plist" ] || { cp "$L/local.pinlock.agent.plist" "$S/Parts/" && mv -f "$L/local.pinlock.agent.plist" "$B/LaunchAgents/"; } || fail "PIN Lock's agent"
[ ! -d "$A/Turn Screen.app" ] || mv "$A/Turn Screen.app" "$B/" || fail "Turn Screen"
[ ! -f "$L/local.turnscreen.auto.plist" ] || mv -f "$L/local.turnscreen.auto.plist" "$B/LaunchAgents/" || fail "Turn Screen's agent"
if [ "$MODE" = move ] && [ "$typed" = 1 ]; then [ "$(may "$S/Parts/local.touch-keyboard.plist")" = 1 ] || fail "the keyboard may not type from its new place (use ./install.sh without \"move\")"; fi
# One icon in the menu bar, the panel's. Turn Screen's two went with it; the keyboard's is hidden by the setting macOS itself keeps for that. The program stays as it is; --check looks at it after its start, and the panel at each login.
[ ! -f "$S/Parts/local.touch-keyboard.plist" ] || { defaults write local.touch-keyboard "NSStatusItem VisibleCC Item-0" -bool false && defaults write local.touch-keyboard "NSStatusItem Visible Item-0" -bool false; } || fail "the keyboard's icon"

# 3. The panel; it starts the others
panel || fail "copying the panel"
"$N/Contents/MacOS/tablet-controls" --take-over || fail "taking over the settings"
[ ! -f "$LOG" ] || : > "$LOG"
start "$L/local.tablet-controls.plist" || fail "starting the panel"
"$N/Contents/MacOS/tablet-controls" --check || fail "not all parts run, or an old icon is still there"
pad=
if [ -f "$S/Add-ons/Touchpad/agent.plist" ]; then
  n=0; while ! grep -q "started;" "$LOG" 2>/dev/null && [ $n -lt 20 ]; do sleep 0.5; n=$((n + 1)); done
  pad=$(grep "started;" "$LOG" 2>/dev/null | tail -1)
  case $pad in *"Input Monitoring yes, Accessibility yes"*) pad=;; *) [ "$MODE" = stay ] || fail "the touchpad helper has no permissions in its new place (use ./install.sh without \"move\")"; pad="${pad:-it did not say}";; esac
fi
trap - EXIT INT TERM HUP
echo "Installed. Way back: \"$S/undo.sh\""
echo "In the menu bar there is one icon of ours now, with sliders. The panel has everything the old ones had."
[ ! -f "$S/Parts/local.touch-keyboard.plist" ] || case $typed in
  1) echo "The keyboard may type.";;
  0) echo "The keyboard may NOT type, and might not before either: allow Touch Keyboard under Privacy & Security, Accessibility.";;
  *) echo "Whether the keyboard may type could not be found out. Please type one letter with it.";;
esac
[ -z "$pad" ] || echo "Look at the touchpad helper's permissions, Input Monitoring and Accessibility. Nothing about them was changed here. It says: $pad"
[ ! -d "$A/PIN Lock.app" ] || echo "PIN Lock.app is still seen in Applications. To hide it, once, with the Mac password:  sudo chflags hidden \"$A/PIN Lock.app\""

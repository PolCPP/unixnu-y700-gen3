#!/bin/sh
# install.sh, undo.sh and the add-on's install.sh in a made-up home with stand-ins for launchd, pgrep, defaults, sysctl, ioreg and sleep (fake/). The stand-in keyboard, as the real ones before 2026-12-31, answers nothing and says only in its log whether it may type. Touches nothing outside its folder.
cd "$(dirname "$0")" || exit 1; T=$PWD; K=$PWD/..; W=$(mktemp -d "${TMPDIR:-/tmp}/tablet-controls-test.XXXXXX") || exit 1
export PATH="$T/fake:$PATH"; bad=0
no() { echo "WRONG: $1"; bad=1; }
app() { mkdir -p "$1/Contents/MacOS"; printf '#!/bin/sh\n%s\n' "$3" > "$1/Contents/MacOS/$2"; chmod 755 "$1/Contents/MacOS/$2"; plutil -create xml1 "$1/Contents/Info.plist"; plutil -insert CFBundleExecutable -string "$2" "$1/Contents/Info.plist"; plutil -insert CFBundleIdentifier -string "x.$2" "$1/Contents/Info.plist"; codesign -f -s - "$1" 2>/dev/null; }
agent() { plutil -create xml1 "$1"; plutil -insert Label -string "$2" "$1"; plutil -insert ProgramArguments -array "$1"; plutil -insert ProgramArguments.0 -string "$3" "$1"; [ -z "$4" ] || plutil -insert ProgramArguments.1 -string "$4" "$1"; plutil -insert KeepAlive -bool YES "$1"; }
world() {   # a home as the tablet's is today, in a folder of its own: world NAME
  export HOME="$W/$1/home" APPS="$W/$1/Applications" FAKE="$W/$1/fake" LOG="$W/$1/log"; unset FAKE_CHECK FAKE_SEES FAKE_SEES_MOVED FAKE_REFUSES FAKE_SCREEN FAKE_TRUST FAKE_TRUST_MOVED FAKE_SILENT; L="$HOME/Library/LaunchAgents"; S="$HOME/Library/Application Support/Tablet Controls"
  mkdir -p "$APPS" "$L" "$HOME/Library/Preferences" "$FAKE/kernel"; echo 90 > "$FAKE/kernel/kern.tb321fu_charge_limit"; echo 0 > "$FAKE/kernel/kern.tb321fu_charge_bypass"; echo 0 > "$FAKE/kernel/kern.tb321fu_cover"
  app "$APPS/Touch Keyboard.app" touch-keyboard 'case $0 in */Parts/*) t=${FAKE_TRUST_MOVED:-1};; *) t=${FAKE_TRUST:-1};; esac; [ -z "$TOUCH_KEYBOARD_LOG" ] || [ -n "$FAKE_SILENT" ] || { echo "[1.000] [bridge] touch screen open"; echo "[1.001] [focus] started trusted=$t"; }'; app "$APPS/Touchpad Helper.app" touchpad-helper; app "$APPS/Turn Screen.app" turn-screen; app "$APPS/PIN Lock.app" pin-lock
  agent "$L/local.touch-keyboard.plist" local.touch-keyboard "$APPS/Touch Keyboard.app/Contents/MacOS/touch-keyboard"; agent "$L/local.touchpad-helper.plist" local.touchpad-helper "$APPS/Touchpad Helper.app/Contents/MacOS/touchpad-helper"
  agent "$L/local.turnscreen.auto.plist" local.turnscreen.auto "$APPS/Turn Screen.app/Contents/MacOS/turn-screen"; agent "$L/local.pinlock.agent.plist" local.pinlock.agent "$APPS/PIN Lock.app/Contents/MacOS/pin-lock" --agent
  for d in local.touch-keyboard local.turnscreen; do plutil -create xml1 "$HOME/Library/Preferences/$d.plist"; plutil -insert Mine -string "$d" "$HOME/Library/Preferences/$d.plist"; done
  for f in "$L"/*.plist; do launchctl bootstrap gui "$f"; done
  mkdir -p "$W/$1/kit"; cp "$K/install.sh" "$K/undo.sh" "$K/local.tablet-controls.plist" "$W/$1/kit/"
  f="$W/$1/kit/local.tablet-controls.plist"; plutil -remove ProgramArguments.0 "$f"; plutil -insert ProgramArguments.0 -string "$APPS/Tablet Controls.app/Contents/MacOS/tablet-controls" "$f"
  app "$W/$1/kit/Tablet Controls.app" tablet-controls 'case $1 in --check) exit ${FAKE_CHECK:-0};; esac'; I="$W/$1/kit/install.sh"
  cp -cRp "$W/$1/kit" "$W/$1/old"; mkdir -p "$W/$1/old/addons/touchpad"; cp "$T/earlier/install.sh" "$T/earlier/undo.sh" "$W/$1/old/"; cp "$T/earlier/tile.plist" "$W/$1/old/addons/touchpad/"     # the package of 2026-12-31 12:20, which took the touchpad over by itself
  mkdir -p "$W/$1/pad"; cp "$K"/addons/touchpad/*.sh "$K"/addons/touchpad/*.plist "$W/$1/pad/"; cp -cRp "$APPS/Touchpad Helper.app" "$W/$1/pad/"; D="$W/$1/pad/install.sh"; U="$S/Add-ons/Touchpad"
  o="$HOME/Library/Application Support/Tablet Controls (old)"; for t in 2026-12-31-110000-1 2026-12-31-111500-2; do mkdir -p "$o/$t/Before"; echo kept > "$o/$t/Before/complete"; done     # from two tries that failed
  picture > "$W/$1/before"
}
picture() { (cd "$W"; find "$APPS" "$L" "$HOME/Library/Preferences" "$FAKE/kernel" "$FAKE/jobs" -type f -exec shasum {} + | sort -k2; find "$APPS" "$L" -type d | sort; ls -lOd "$APPS"/* 2>/dev/null | awk '{print $5}'); }
same() { picture | diff "$W/$1/before" - > "$W/$1/diff" || { no "$2: not as before"; head -8 "$W/$1/diff"; }; }
all="local.pinlock.agent local.tablet-controls local.touch-keyboard local.touchpad-helper "
earlier() { "$W/$1/old/install.sh" > "$W/$1/out" 2>&1 && [ -f "$U/agent.plist" ] && [ "$(jobs)" = "$all" ] || { no "the earlier package"; cat "$W/$1/out"; }; "$I" > "$W/$1/out" 2>&1 || { no "update of the earlier package"; cat "$W/$1/out"; }; }      # as the tablet is after the update
jobs() { ls "$FAKE/jobs" | tr '\n' ' '; }
clean() { ! grep -E "^(TWICE|MISSING|EXTRA)" "$FAKE/orders" || no "$1: a part twice, missing or with its old path"; [ "$(cat "$HOME/Library/Application Support/Tablet Controls (old)"/2026-12-31-11*/Before/complete)" = "$(printf "kept\\nkept")" ] || no "$1: the older tries were touched"; }

mode() {   # all of it in one way: mode NAME stay|move
world $1; m=$2; h=$(codesign -dvvv "$APPS/Touch Keyboard.app" 2>&1 | grep ^CDHash); if [ $m = stay ]; then place=$APPS; else place="$S/Parts"; fi; : > "$FAKE/orders"
"$I" $m > "$W/$1/out" || { no "install"; cat "$W/$1/out"; }; clean install; ! grep -q touchpad "$FAKE/orders" && ! grep -qi touchpad "$W/$1/out" && [ -z "$(ls "$S/Add-ons")" ] || no "the core has something to do with a touchpad"
[ "$(jobs)" = "local.pinlock.agent local.tablet-controls local.touch-keyboard local.touchpad-helper " ] || no "jobs after install: $(jobs)"
[ "$(cat "$FAKE/jobs/local.touch-keyboard")" = "$place/Touch Keyboard.app/Contents/MacOS/touch-keyboard" ] && [ "$(cat "$FAKE/jobs/local.touchpad-helper")" = "$APPS/Touchpad Helper.app/Contents/MacOS/touchpad-helper" ] || no "places"
for f in "$S/Parts/local.touch-keyboard.plist"; do [ "$(plutil -extract ProgramArguments raw "$f")" = 1 ] || no "$f has more than the program"; done
! grep -q TOUCH_KEYBOARD_LOG "$S/Parts/local.touch-keyboard.plist" && [ ! -e "$S/check" ] || no "the keyboard's log is left on"
[ "$(ls "$L" | tr '\n' " ")" = "local.tablet-controls.plist local.touchpad-helper.plist " ] || no "agents after install: $(ls "$L")"
[ "$h" = "$(codesign -dvvv "$place/Touch Keyboard.app" 2>&1 | grep ^CDHash)" ] || no "the keyboard's code hash changed"
if [ $m = stay ]; then ls -lOd "$APPS/Touch Keyboard.app" | grep -q hidden && ! ls -lOd "$APPS/Touchpad Helper.app" | grep -q hidden || no "not hidden in place"; else [ "$(ls "$APPS" | tr '\n' ,)" = "PIN Lock.app,Tablet Controls.app,Touchpad Helper.app," ] || no "apps after install: $(ls "$APPS")"; fi
[ "$(plutil -extract "NSStatusItem VisibleCC Item-0" raw "$HOME/Library/Preferences/local.touch-keyboard.plist")" = false ] && [ ! -s "$FAKE/icon" ] || no "the keyboard started with its icon"; [ ! -e "$APPS/Turn Screen.app" ] && [ ! -e "$FAKE/jobs/local.turnscreen.auto" ] || no "Turn Screen and its icons are still there"
[ "$(plutil -extract ProgramArguments.1 raw "$S/Parts/local.pinlock.agent.plist")" = --agent ] || no "PIN agent"
grep -q "The keyboard may type" "$W/$1/out" && grep -q "sudo chflags hidden" "$W/$1/out" || no "its words"
: > "$FAKE/orders"; "$I" > /dev/null || no "update"; ! grep -E "bootout.*(keyboard|touchpad|pinlock)" "$FAKE/orders" || no "an update touches the parts"
[ "$(jobs)" = "local.pinlock.agent local.tablet-controls local.touch-keyboard local.touchpad-helper " ] || no "jobs after update: $(jobs)"
echo 80 > "$FAKE/kernel/kern.tb321fu_charge_limit"; echo 3 > "$FAKE/kernel/kern.tb321fu_cover"; plutil -insert New -string x "$HOME/Library/Preferences/local.touch-keyboard.plist"; plutil -replace Mine -string other "$HOME/Library/Preferences/local.touch-keyboard.plist"
plutil -create xml1 "$HOME/Library/Preferences/local.pinlock.settings.plist"; plutil -create xml1 "$HOME/Library/Preferences/local.tablet-controls.plist"
: > "$FAKE/orders"; "$S/undo.sh" > "$W/$1/out" || { no "undo"; cat "$W/$1/out"; }; clean undo; same $1 "undo"; [ -s "$FAKE/icon" ] || no "undo: the keyboard has no icon again"; [ ! -e "$S" ] || no "undo leaves $S"
"$I" $m > /dev/null || no "a second install"; "$S/undo.sh" > /dev/null || no "a second undo"; same $1 "second undo"
exit $bad
}
stay() { mode stay stay; }
move() { mode move move; }
usual() { world usual; "$I" > /dev/null && [ -d "$APPS/Touch Keyboard.app" ] || no "without a word it does not stay"; exit $bad; }
refuses() {   # refuses NAME WHY WORD MODE: it must say so, end with an error and leave all as before
  "$I" $4 > "$W/$1/out" 2>&1 && no "$2, and it says all is well"; clean "$2"; same $1 "$2"; grep -q "$3" "$W/$1/out" || { no "$2: its words"; cat "$W/$1/out"; }; [ ! -e "$S" ] || no "$2: leaves $S"
}
lost() { world lost; FAKE_TRUST_MOVED=0 refuses lost "keyboard not allowed in its new place" "may not type from its new place" move; exit $bad; }
before() {   # what was not allowed before is no reason to stop, but it is said
world before; FAKE_TRUST=0 "$I" > "$W/before/out" || no "stops for a permission that was missing before"; grep -q "may NOT type" "$W/before/out" || no "does not say it"; "$S/undo.sh" >/dev/null; same before "undo"
FAKE_SILENT=1 "$I" > "$W/before/out" || no "stops when the keyboard says nothing"; grep -q "Please type one letter" "$W/before/out" || no "does not say that it could not be checked"; exit $bad
}
broken() {
world broken; FAKE_CHECK=1 refuses broken "a part does not run" "not all parts run"; for j in local.tablet-controls local.touch-keyboard; do ( export FAKE_REFUSES=$j; "$I" >/dev/null 2>&1 ) && no "$j does not start, and it says all is well"; [ $j = local.touch-keyboard ] || same broken "$j does not start"; [ ! -e "$S" ] || { "$S/undo.sh" >/dev/null 2>&1; }; done; exit $bad
}
locked() {
world locked; : > "$FAKE/orders"
for s in locked console away; do FAKE_SCREEN=$s refuses locked "screen $s" "Nothing was changed"; done; [ ! -s "$FAKE/orders" ] || no "locked, and it has already done something: $(cat "$FAKE/orders")"
FAKE_SCREEN=nothing "$I" > "$W/locked/out" && grep -q "Could not find out whether the screen is locked" "$W/locked/out" || no "unknown screen"; exit $bad
}
today() {   # the tablet as it is: the earlier package took the touchpad in. The update touches neither it nor its place; the plugin's package only renews its description
world today; h=$(codesign -dvvv "$APPS/Touchpad Helper.app" 2>&1 | grep ^CDHash); "$W/today/old/install.sh" > /dev/null || no "the earlier package"; plutil -insert speed -float 1.4 "$HOME/Library/Preferences/local.touchpad-helper.plist" 2>/dev/null || { plutil -create xml1 "$HOME/Library/Preferences/local.touchpad-helper.plist"; plutil -insert speed -float 1.4 "$HOME/Library/Preferences/local.touchpad-helper.plist"; }
look() { (cd "$W/today"; shasum "$U/agent.plist" "$HOME/Library/Preferences/local.touchpad-helper.plist"; cat "$FAKE/jobs/local.touchpad-helper"; ls -lOd "$APPS/Touchpad Helper.app"; ls -li "$APPS/Touchpad Helper.app/Contents/MacOS"); }
look > "$W/today/look"; shasum "$U/tile.plist" > "$W/today/tile"; : > "$FAKE/orders"; "$I" > "$W/today/out" || { no "update"; cat "$W/today/out"; }; clean update
! grep -E "touchpad|touch-keyboard|pinlock" "$FAKE/orders" || no "the update touches a part or a plugin"; look | diff "$W/today/look" - && shasum "$U/tile.plist" | diff "$W/today/tile" - || no "the update changes the plugin"; [ "$(jobs)" = "$all" ] || no "after the update: $(jobs)"
: > "$FAKE/orders"; "$D" > "$W/today/out" || { no "the plugin's package"; cat "$W/today/out"; }; ! grep -vE "^print" "$FAKE/orders" || no "the plugin's package touches a program that is there"; look | diff "$W/today/look" - || no "the plugin's package changes the program"
grep -q "Input Monitoring" "$U/tile.plist" && grep -q "Only its description is new" "$W/today/out" || no "description"
app "$W/today/pad/Touchpad Helper.app" touchpad-helper "# another build"; "$D" > "$W/today/out" && look | diff "$W/today/look" - && grep -q "Another build" "$W/today/out" || no "another build replaces the one with the permissions"
"$D" new > /dev/null && [ "$(cat "$FAKE/jobs/local.touchpad-helper")" = "$U/Touchpad Helper.app/Contents/MacOS/touchpad-helper" ] && [ ! -e "$APPS/Touchpad Helper.app" ] || no "new"; clean new
"$S/undo.sh" > "$W/today/out" || { no "undo"; cat "$W/today/out"; }; same today "undo"; [ ! -e "$S" ] || no "undo leaves $(find "$S")"; [ "$h" = "$(codesign -dvvv "$APPS/Touchpad Helper.app" 2>&1 | grep ^CDHash)" ] || no "undo brings another build"; exit $bad
}
taken() {   # Remove in the panel (Parts.remove, see logic.swift) and then undo; and a plugin that undo knows nothing of
world taken; earlier taken; r="$S/Removed/2026-12-31-150000-ABCD"; mkdir -p "$r"; launchctl bootout x/local.touchpad-helper; mv "$APPS/Touchpad Helper.app" "$U" "$r/"
mkdir -p "$S/Add-ons/Lamp"; app "$S/Add-ons/Lamp/Lamp.app" lamp; agent "$S/Add-ons/Lamp/agent.plist" x.lamp "$S/Add-ons/Lamp/Lamp.app/Contents/MacOS/lamp"; launchctl bootstrap x "$S/Add-ons/Lamp/agent.plist"
"$S/undo.sh" > "$W/taken/out" || { no "undo"; cat "$W/taken/out"; }; same taken "undo after Remove"; [ "$(ls "$S")" = Add-ons ] && [ "$(ls "$S/Add-ons")" = Lamp ] && grep -q "other plugins are kept" "$W/taken/out" || no "another plugin is not kept: $(ls "$S" "$S/Add-ons")"
"$I" > /dev/null && [ -e "$FAKE/jobs/x.lamp" ] || no "the kept plugin does not run after a new installation"; clean taken
"$S/undo.sh" > /dev/null; rm -rf "$S/Add-ons"; earlier taken; mv "$APPS/Touchpad Helper.app" "$W/taken/"; launchctl bootout x/local.touchpad-helper; "$S/undo.sh" > "$W/taken/out" || no "undo stops because an app is gone"; grep -q "not there any more" "$W/taken/out" && [ ! -e "$L/local.touchpad-helper.plist" ] && [ -d "$APPS/Touch Keyboard.app" ] || no "undo with an app that is gone"; exit $bad
}
adopts() {  # a new installation beside a touchpad helper that runs by itself; its package then makes it a plugin, in its place
world adopts; "$I" > /dev/null; i=$(ls -i "$APPS/Touchpad Helper.app/Contents/MacOS"); "$D" > "$W/adopts/out" || { no "adopt"; cat "$W/adopts/out"; }; clean adopt
[ "$(jobs)" = "$all" ] && [ ! -e "$L/local.touchpad-helper.plist" ] && [ "$(cat "$FAKE/jobs/local.touchpad-helper")" = "$APPS/Touchpad Helper.app/Contents/MacOS/touchpad-helper" ] && [ "$i" = "$(ls -i "$APPS/Touchpad Helper.app/Contents/MacOS")" ] && [ -f "$U/tile.plist" ] || no "not the same program as a plugin"
p="$HOME/Library/Preferences/local.tablet-controls.plist"; plutil -create xml1 "$p"; plutil -insert AddOnsOff -array "$p"; plutil -insert AddOnsOff.0 -string Touchpad "$p"; launchctl bootout x/local.touchpad-helper; "$D" > "$W/adopts/out"; [ ! -e "$FAKE/jobs/local.touchpad-helper" ] && grep -q "switched off" "$W/adopts/out" || no "starts a plugin that is switched off"
"$D" remove > /dev/null || no "remove"; [ ! -e "$U" ] && [ ! -e "$APPS/Touchpad Helper.app" ] || no "not removed"; [ "$("$D" what)" = "install.sh, or install.sh new, or install.sh remove" ] || no "a wrong word"; exit $bad
}
partly() { world partly; mkdir -p "$S/Before/LaunchAgents"; "$I" >/dev/null || no "a try that ended early stops the next one"; "$S/undo.sh" >/dev/null; same partly "undo"; exit $bad; }

# each order the script gives fails once, one after the other: afterwards all is as before, or all is installed
stumble="mv cp plutil chflags defaults launchctl mkdir chmod touch codesign"
mkdir "$W/stumble"; for c in $stumble; do printf '#!/bin/sh\nPATH=%s\nn=$(cat "$FAKE/count" 2>/dev/null || echo 0); echo $((n + 1)) > "$FAKE/count"; [ $n != "$FAKE_FAIL" ] || { echo "%s $*" > "$FAKE/failed"; exit 1; }\nexec %s "$@"\n' "'$PATH'" $c $c > "$W/stumble/$c"; chmod 755 "$W/stumble/$c"; done
again() { rm -rf "${W:?}/$1"; cp -cRp "$W/$1.new" "$W/$1"; }                # the same world, new; quicker than making one
each() {   # each NAME MODE FIRST STEP
  n=$3; ended=0; tried=0; world $1; cp -cRp "$W/$1" "$W/$1.new"
  while [ $n -lt 200 ]; do
    again $1; quiet=$PATH; export FAKE_FAIL=$n PATH="$W/stumble:$PATH"; "$I" $2 > "$W/$1/out" 2>&1; code=$?; export PATH="$quiet"; unset FAKE_FAIL
    [ -e "$FAKE/failed" ] || break
    tried=$((tried + 1)); what="$(cut -c1-110 "$FAKE/failed" | sed "s,$W/,,g")"; clean "$n $what"
    if [ $code = 0 ]; then ended=$((ended + 1)); [ "$(jobs)" = "local.pinlock.agent local.tablet-controls local.touch-keyboard local.touchpad-helper " ] || no "$n fails ($what), says installed, but runs: $(jobs)"; "$S/undo.sh" > /dev/null 2>&1 || no "$n: undo"
    else [ ! -e "$S" ] || no "$n fails ($what): leaves $(ls "$S")"; fi
    same $1 "$n fails ($what)"; n=$((n + $4))
  done
  echo "$1 from $3: $tried orders failed once, $ended of them were made good at once"; exit $bad
}
updates() {   # updates NAME FIRST STEP: a newer panel over this one; a failure leaves the old one running
  n=$2; tried=0; world $1; if [ "$4" ]; then "$W/$1/old/install.sh" > /dev/null; else "$I" > /dev/null; fi || no "install"; codesign -f -s - -i newer "$W/$1/kit/Tablet Controls.app" 2>/dev/null; cp -cRp "$W/$1" "$W/$1.new"
  while [ $n -lt 200 ]; do
    again $1; quiet=$PATH; export FAKE_FAIL=$n PATH="$W/stumble:$PATH"; "$I" > "$W/$1/out" 2>&1; code=$?; export PATH="$quiet"; unset FAKE_FAIL
    [ -e "$FAKE/failed" ] || break
    tried=$((tried + 1)); what="$(cut -c1-110 "$FAKE/failed" | sed "s,$W/,,g")"; new=$(codesign -dvv "$APPS/Tablet Controls.app" 2>&1 | grep -c "Identifier=newer")
    [ $n = 0 ] || [ $code-$new = 0-1 ] || [ $code-$new = 1-0 ] || no "update, $n fails ($what): code $code, new $new"; codesign --verify --strict "$APPS/Tablet Controls.app" || no "update, $n fails ($what): the panel is damaged"
    [ "$(jobs)" = "local.pinlock.agent local.tablet-controls local.touch-keyboard local.touchpad-helper " ] || no "update, $n fails ($what): runs $(jobs)"; n=$((n + $3))
  done
  echo "update from $2: $tried orders failed once"; exit $bad
}
undoes() {   # undoes NAME FIRST STEP: the same with undo.sh: it says so, and the second time it is done
  n=$2; tried=0; world $1; if [ "$4" ]; then earlier $1; else "$I" > /dev/null || no "install"; fi; cp -cRp "$W/$1" "$W/$1.new"
  while [ $n -lt 200 ]; do
    again $1; quiet=$PATH; export FAKE_FAIL=$n PATH="$W/stumble:$PATH"; "$S/undo.sh" > "$W/$1/out" 2>&1; code=$?; export PATH="$quiet"; unset FAKE_FAIL
    [ -e "$FAKE/failed" ] || break
    tried=$((tried + 1)); what="$(cut -c1-110 "$FAKE/failed" | sed "s,$W/,,g")"; [ $code = 0 ] || [ ! -f "$S/Before/complete" ] || "$S/undo.sh" > /dev/null 2>&1 || no "undo, $n fails ($what): the second time too"
    same $1 "undo, $n fails ($what), code $code"; n=$((n + $3))
  done
  echo "undo from $2: $tried orders failed once"; exit $bad
}
bare() {
world bare; for x in "Touch Keyboard" "Touchpad Helper" "Turn Screen" "PIN Lock"; do mv "$APPS/$x.app" "$FAKE/"; done; for j in "$L"/*; do n=$(basename "$j" .plist); launchctl bootout x/$n; mv "$j" "$FAKE/"; done; picture > "$W/bare/before"
"$I" > /dev/null || no "install on a tablet without the old apps"; [ "$(jobs)" = "local.tablet-controls " ] && [ ! -e "$S/Add-ons/Touchpad" ] || no "bare: $(jobs)"
mkdir "$W/add"; cp "$K"/addons/touchpad/*.sh "$K"/addons/touchpad/*.plist "$W/add/"; app "$W/add/Touchpad Helper.app" touchpad-helper; rm -rf "$W/bare/pad"
"$W/add/install.sh" > /dev/null || no "add-on"; [ -f "$S/Add-ons/Touchpad/tile.plist" ] && [ ! -e "$L/local.touchpad-helper.plist" ] && [ -e "$FAKE/jobs/local.touchpad-helper" ] || no "add-on not in its place"
"$W/add/install.sh" remove > /dev/null || no "remove"; [ -d "$(echo "$S"/Removed/*/Touchpad)" ] && [ ! -e "$S/Add-ons/Touchpad" ] && [ ! -e "$FAKE/jobs/local.touchpad-helper" ] || no "add-on not removed"
"$S/undo.sh" > /dev/null || no "undo bare"; same bare "undo bare"
"$W/add/install.sh" > /dev/null; [ -d "$APPS/Touchpad Helper.app" ] && [ -f "$L/local.touchpad-helper.plist" ] || no "add-on by itself"
exit $bad
}
clocks() {   # Swift's own sleep and clocks are wrong on the tablet (src/Pause.swift); the check must also find a made-up one
sleeps() { grep -rnE '(Task|[cC]lock)[^ ]*\.sleep|\.sleep\((for|until|nanoseconds):|(Continuous|Suspending)Clock|clock: *\.|TimelineView|(phase|keyframe|Phase|Keyframe)Animator' --include='*.swift' "$@"; }
! sleeps "$K/src" "$K/addons" || no "Swift's own sleep or clock, use pause()"
mkdir "$W/made-up"; n=0; for x in 'try? await Task.sleep(for: .seconds(1))' 'try await Task<Never, Never>.sleep(nanoseconds: 5)' 'try await clock.sleep(until: x)' 'let c = ContinuousClock()' 'Task.sleep(until: .now, clock: .suspending)'; do n=$((n + 1)); echo "$x" > "$W/made-up/$n.swift"; sleeps "$W/made-up/$n.swift" > /dev/null || no "the check does not see: $x"; done
echo 'Thread.sleep(forTimeInterval: 1); await pause(1)' > "$W/made-up/fine.swift"; ! sleeps "$W/made-up/fine.swift" || no "the check sees too much"
exit $bad
}
# all at the same time, each in a world of its own; "scripts.sh each" is the part where every single order fails once (some minutes); with ONE=1 one after the other
pids=; run() { as=$1; shift; ( "$@" ) > "$W/$as.said" 2>&1 & if [ -n "$ONE" ]; then wait $! || bad=1; else pids="$pids $!"; fi; }
if [ "$1" = each ]; then
  for n in 0 1; do run each-today-undo$n undoes tundo$n $n 2 today; run each-stay$n each stay$n stay $n 2; run each-move$n each move$n move $((n + 26)) 2; run each-undo$n undoes undo$n $n 2; done; run each-update updates update 0 2; run each-today updates today 1 2 today        # up to 26 both ways are the same
else for n in stay move usual lost today taken adopts before broken locked partly bare clocks; do run $n $n; done; fi
for p in $pids; do wait $p || bad=1; done
[ $bad = 0 ] && { [ "$1" != each ] || cat "$W"/each-*.said; echo "scripts${1:+, }$1: ok"; } || { cat "$W"/*.said; echo "the made-up homes are in $W"; }
exit $bad

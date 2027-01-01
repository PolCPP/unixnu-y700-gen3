#!/bin/sh
# update.sh in a made-up home with stand-ins for launchd, pgrep and sleep (fake/). Touches nothing outside its folder.
cd "$(dirname "$0")" || exit 1; T=$PWD; W=$(mktemp -d "${TMPDIR:-/tmp}/touch-keyboard-test.XXXXXX") || exit 1
export PATH="$T/fake:$PATH"; bad=0; n=0
no() { echo "WRONG: $w: $1"; bad=1; }
yes() { n=$((n + 1)); [ "$1" = "$2" ] || no "$3: \"$1\", not \"$2\""; }
app() { mkdir -p "$1/Contents/MacOS"; printf '#!/bin/sh\n# %s\n' "$2" > "$1/Contents/MacOS/touch-keyboard"; chmod 755 "$1/Contents/MacOS/touch-keyboard"; cp ../Info.plist "$1/Contents/"; codesign -f -s - "$1" 2>/dev/null; }
which() { sed -n '2s/# //p' "$1/Contents/MacOS/touch-keyboard" 2>/dev/null; }
hid() { ls -ldO "$A" | awk '{print $5}'; }
job() { cat "$FAKE/jobs/local.touch-keyboard" 2>/dev/null; }
world() {   # NAME NEW [plain]: the old one hidden and started by Tablet Controls, or plain in LaunchAgents
  w=$1; export HOME="$W/$1/home" FAKE="$W/$1/fake"; A="$W/$1/Applications/Touch Keyboard.app"; O="$HOME/Library/Application Support/Touch Keyboard (old)"; mkdir -p "$HOME/Library/LaunchAgents" "$FAKE" "$W/$1/kit"
  app "$A" old; app "$W/$1/kit/Touch Keyboard.app" "$2"; cp ../update.sh "$W/$1/kit/"; I="$W/$1/kit/update.sh"
  if [ -n "$3" ]; then P="$HOME/Library/LaunchAgents/local.touch-keyboard.plist"; else P="$HOME/Library/Application Support/Tablet Controls/Parts/local.touch-keyboard.plist"; mkdir -p "$(dirname "$P")"; chflags hidden "$A"; fi
  cp ../local.touch-keyboard.plist "$P"; plutil -remove ProgramArguments.0 "$P"; plutil -insert ProgramArguments.0 -string "$A/Contents/MacOS/touch-keyboard" "$P"; yes "$(plutil -extract ProgramArguments raw "$P")" "$(plutil -extract ProgramArguments raw ../local.touch-keyboard.plist)" "words in ProgramArguments"; launchctl bootstrap gui "$P"; sum=$(shasum "$P")
}
asbefore() { yes "$(which "$A")" old "the old app"; yes "$(job)" "$A/Contents/MacOS/touch-keyboard" "it runs"; yes "$(shasum "$P")" "$sum" "the launch agent"; codesign --verify --strict "$A" || no signature; }

for kind in "" plain; do
  world "good$kind" new $kind; flag=$(hid)
  "$I" > "$W/out" || { no install; cat "$W/out"; }
  yes "$(which "$A")" new "new app"; yes "$(hid)" "$flag" hidden; yes "$(job)" "$A/Contents/MacOS/touch-keyboard" runs; yes "$(shasum "$P")" "$sum" agent
  yes "$(find "$HOME" -name '*.plist' -path '*local.touch*' | wc -l | tr -d ' ')" 1 "one launch agent"; yes "$(which "$(cat "$O/last")/Touch Keyboard.app")" old "old one kept"
  "$I" | grep -q "installed already" || no "a second time"
  mv "$W/$w/kit" "$W/$w/kit gone"                                       # the way back must not need the package
  "$O/update.sh" back > "$W/out" || { no back; cat "$W/out"; }; asbefore; yes "$(hid)" "$flag" "hidden after back"
  "$O/update.sh" back > "$W/out" || { no forth; cat "$W/out"; }; yes "$(which "$A")" new "new again"; yes "$(hid)" "$flag" "hidden after forth"
  "$O/update.sh" back > "$W/out" || no "back again"; asbefore
done
for f in REFUSED CRASHES; do world $f $f; "$I" > "$W/out" && no "says all is well"; asbefore; yes "$(hid)" hidden hidden; [ ! -e "$O/last" ] || no "a way back that is none"; done
world broken new; echo x >> "$W/broken/kit/Touch Keyboard.app/Contents/MacOS/touch-keyboard"; "$I" > "$W/out" 2>&1 && no "takes a changed app"; asbefore; yes "$(grep -c bootout "$FAKE/orders")" 0 "not even stopped"
world stuck new; touch "$FAKE/stuck"; "$I" > "$W/out" && no "says all is well"; asbefore
world viainstall new; cp ../install.sh "$W/viainstall/kit/"; sed -i '' "s|^a=\"/Applications|a=\"$W/viainstall/Applications|" "$W/viainstall/kit/install.sh"; "$W/viainstall/kit/install.sh" > "$W/out" || no install
yes "$(which "$A")" new "new app"; yes "$(which "$(cat "$O/last")/Touch Keyboard.app")" old "install.sh keeps the old one too"; [ ! -e "$HOME/Library/LaunchAgents/local.touch-keyboard.plist" ] || no "a second launch agent"
world noback new; "$I" back > "$W/out" && no "goes back to nothing"; asbefore
world backfails new; "$I" > /dev/null; app "$(cat "$O/last")/Touch Keyboard.app" CRASHES; "$O/update.sh" back > "$W/out" && no "says all is well"
yes "$(which "$A")" new "the newer stays"; yes "$(job)" "$A/Contents/MacOS/touch-keyboard" runs; yes "$(which "$(cat "$O/last")/Touch Keyboard.app")" CRASHES "the older is where it was"
echo "$n comparisons, $([ $bad = 0 ] && echo all right || echo NOT all right); made-up homes in $W"; exit $bad

#!/bin/sh
# Tests the logic and the scripts, builds Tablet Controls.app and out/tablet-controls.tgz. "./build.sh shots" also draws the panel into out/shots/solid
# and photographs the glass into out/shots/glass, from windows of its own below the wallpaper, only if this terminal may take pictures already. Installs and shows nothing.
# ONE=1 ./build.sh compiles one thing after the other and tries the scripts one by one beside it: two processes at most, for a computer that is busy or short of power.
# KEYBOARD: ../touch-keyboard, to check the words the panel says to the keyboard, as port.py makes it: that takes some of the original's words away.
cd "$(dirname "$0")" && set -e
export SDKROOT=$(DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer xcrun --sdk macosx --show-sdk-path); G="-target arm64-apple-macos26.0"; mkdir -p out/shots out/tiles/Touchpad
KEYBOARD=${KEYBOARD:-../touch-keyboard}; unset KEYBOARD_SOURCE
if [ -f "$KEYBOARD/port.py" ]; then mkdir -p out/keyboard; python3 -I "$KEYBOARD/port.py" "$KEYBOARD/src" out/keyboard; cat "$KEYBOARD"/app/Core.swift "$KEYBOARD"/app/main.swift "$KEYBOARD"/own/*.swift > out/keyboard/own.txt; export KEYBOARD_SOURCE="$PWD/out/keyboard/OPDKeyboardPanel.swift"; fi
plutil -lint -s Info.plist local.tablet-controls.plist addons/touchpad/tile.plist addons/touchpad/agent.plist; for s in *.sh addons/touchpad/*.sh test/*.sh test/fake/*; do sh -n $s; done
most="src/Kernel.swift src/Pause.swift src/Turning.swift src/Reading.swift src/AddOn.swift src/Panel.swift src/Parts.swift src/Pin.swift src/Rules.swift src/Window.swift src/Preview.swift src/GlassCheck.swift src/Compare.swift"
alone() { [ -z "$ONE" ] || wait $1; }; late() { [ -n "$ONE" ] || wait $1; }  # with ONE each compiler is waited for at once, otherwise two run side by side; a failure of any ends this script
test/scripts.sh & scripts=$!
swiftc -O -wmo $G src/*.swift -o out/tablet-controls & app=$!; alone $app
swiftc -Onone $G -parse-as-library $most test/logic.swift -o out/logic; out/logic "$PWD/addons/touchpad" "$PWD/test/fake/launchctl"
late $app; ! nm -u out/tablet-controls | grep -E '5sleep|(Continuous|Suspending)Clock' || { echo "the program uses Swift's own sleep"; exit 1; }
if [ "$1" = shots ]; then mkdir -p out/shots/solid out/shots/glass; swiftc -Onone $G -parse-as-library $most test/photo.swift -o out/photo & photo=$!; alone $photo; swiftc -Onone $G -parse-as-library $most test/shot.swift -o out/shot; cp addons/touchpad/*.plist out/tiles/Touchpad/; out/shot out/shots/solid out/tiles; late $photo; out/photo out/shots/glass; out/photo out/shots/glass check; fi
wait $scripts
k=$(mktemp -d)/kit; b="$k/Tablet Controls.app"; mkdir -p "$b/Contents/MacOS" "$b/Contents/Resources" "$k"; cp Info.plist "$b/Contents/"; cp LICENSE "$b/Contents/Resources/"
swiftc $G test/icon.swift -o out/icon; out/icon out/icon.iconset; iconutil -c icns out/icon.iconset -o "$b/Contents/Resources/icon.icns"
cp out/tablet-controls "$b/Contents/MacOS/"
codesign -f -s - "$b" 2>/dev/null; codesign --verify --strict "$b"; cp install.sh undo.sh local.tablet-controls.plist "$k/"
! grep -rliE "touchpad|hailuck|a1916" "$k" || { echo "the core package knows a plugin by name"; exit 1; }
COPYFILE_DISABLE=1 tar czf out/tablet-controls.tgz -C "$(dirname "$k")" kit; ls -l out/tablet-controls.tgz; echo "$k" > out/last-kit
rm -f "$HOME"/Library/Preferences/local.tablet-controls.test-*.plist                          # what the logic test leaves behind, empty

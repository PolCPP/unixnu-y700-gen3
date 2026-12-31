#!/bin/sh
# Builds Touch Keyboard.app and touch-keyboard.tgz. The keyboard's own sources are in src/, as the OPPO Pad Mini project has them.
cd "$(dirname "$0")" && set -e
export SDKROOT=$(DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer xcrun --sdk macosx --show-sdk-path)
python3 -I port.py src app
b="Touch Keyboard.app"; rm -rf "$b"; mkdir -p "$b/Contents/MacOS" "$b/Contents/Resources"; cp Info.plist "$b/Contents/"; cp LICENSE "$b/Contents/Resources/"
swiftc -O -target arm64-apple-macos26.0 app/*.swift own/*.swift -o "$b/Contents/MacOS/touch-keyboard" > build.log 2>&1 || { grep -A3 "error:" build.log; exit 1; }
codesign -f -s - "$b"; codesign --verify --strict "$b"; plutil -lint -s Info.plist local.touch-keyboard.plist
COPYFILE_DISABLE=1 tar czf touch-keyboard.tgz "$b" local.touch-keyboard.plist install.sh update.sh state.js gapcheck.js; ls -l touch-keyboard.tgz

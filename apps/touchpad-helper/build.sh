#!/bin/sh
# Tests the finger logic, then builds Touchpad Helper.app and touchpad-helper.tgz
cd "$(dirname "$0")" && set -e
t=$(mktemp -d); clang -Wall -Wno-unused-function -O1 -fsanitize=address,undefined -fobjc-arc test.m -framework Foundation -o $t/test; $t/test
b="Touchpad Helper.app"; rm -rf "$b"; mkdir -p "$b/Contents/MacOS"; cp Info.plist "$b/Contents/"
clang -Wall -O2 -fobjc-arc -mmacosx-version-min=14.0 -arch arm64 main.m -framework AppKit -framework IOKit -o "$b/Contents/MacOS/touchpad-helper"
codesign -f -s - "$b"; codesign --verify --strict "$b"; plutil -lint -s Info.plist local.touchpad-helper.plist
COPYFILE_DISABLE=1 tar czf touchpad-helper.tgz "$b" local.touchpad-helper.plist install.sh; rm -rf $t; ls -l touchpad-helper.tgz

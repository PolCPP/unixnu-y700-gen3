#!/bin/sh
# Packs the add-on: the program as touchpad-helper/build.sh made it, its tile, its launchd job. HELPER: that folder, already built. The package: ../../out/touchpad-add-on.tgz
cd "$(dirname "$0")" && set -e
H=${HELPER:-../../../touchpad-helper}; [ -d "$H/Touchpad Helper.app" ] || { echo "build $H first"; exit 1; }
plutil -lint -s tile.plist agent.plist; o=$(mktemp -d); mkdir -p "$o/touchpad" ../../out
cp -R "$H/Touchpad Helper.app" tile.plist agent.plist install.sh README.md "$o/touchpad/"; codesign --verify --strict "$o/touchpad/Touchpad Helper.app"
COPYFILE_DISABLE=1 tar czf ../../out/touchpad-add-on.tgz -C "$o" touchpad; ls -l ../../out/touchpad-add-on.tgz

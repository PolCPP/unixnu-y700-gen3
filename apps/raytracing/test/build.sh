#!/bin/zsh
# SPDX-License-Identifier: MIT
# build.sh [OUT] - builds the test apps for the tablet on a Mac with Xcode: RayCheck.app (with a helper app inside), RayBox.app (the same in a sandbox) and RayOther.app
# (never on the list), and puts the command raytracing and run-tablet.sh beside them
set -e; cd ${0:A:h}; O=${1:-out}; mkdir -p $O; rm -rf $O/RayCheck.app $O/RayBox.app $O/RayOther.app
xcrun -sdk macosx clang++ -arch arm64 -mmacosx-version-min=15.0 -std=c++20 -O2 -fobjc-arc -w raycheck.mm -o $O/raycheck.bin -framework Foundation -framework Metal -framework MetalPerformanceShaders
app() { # PLACE NAME IDENTIFIER [ENTITLEMENT...]
    mkdir -p $1/Contents/MacOS; cp $O/raycheck.bin $1/Contents/MacOS/$2; local p=$1/Contents/Info.plist k
    plutil -create xml1 $p; for k in CFBundleIdentifier=$3 CFBundleExecutable=$2 CFBundleName=$2 CFBundlePackageType=APPL CFBundleShortVersionString=1.0 CFBundleVersion=1 LSMinimumSystemVersion=15.0; do plutil -insert ${k%%=*} -string ${k#*=} $p; done; plutil -insert LSUIElement -bool true $p
}
sign() { local place=$1 e=$O/entitlements.plist k; shift; if (( $# )); then plutil -create xml1 $e; for k in $@; do plutil -insert ${k//./\\.} -bool true $e; done; codesign -s - -f --entitlements $e $place; rm $e; else codesign -s - -f $place; fi }
app $O/RayCheck.app RayCheck org.unixnu.raycheck; app $O/RayCheck.app/Contents/Helpers/RayHelper.app RayHelper org.unixnu.somehelper; sign $O/RayCheck.app/Contents/Helpers/RayHelper.app; sign $O/RayCheck.app
app $O/RayBox.app RayBox ${BOX_ID:-org.unixnu.raybox}; app $O/RayBox.app/Contents/Helpers/RayHelper.app RayHelper org.unixnu.boxhelper; sign $O/RayBox.app/Contents/Helpers/RayHelper.app com.apple.security.app-sandbox com.apple.security.inherit; sign $O/RayBox.app com.apple.security.app-sandbox
app $O/RayOther.app RayOther org.unixnu.raycheck.other; sign $O/RayOther.app
rm $O/raycheck.bin; cp ../raytracing run-tablet.sh $O/; for a in $O/*.app; do codesign --verify --deep --strict $a && echo "$a $(codesign -dvvv $a 2>&1 | sed -n 's/^CDHash=//p')"; done

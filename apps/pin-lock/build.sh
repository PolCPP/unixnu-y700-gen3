#!/bin/sh
# Builds the login plug-in, the root helper, the control tool and PIN Lock.app into out/pin-lock.tgz.
cd "$(dirname "$0")" && set -e
X=/Applications/Xcode.app/Contents/Developer; T=$X/Toolchains/XcodeDefault.xctoolchain; export DEVELOPER_DIR=$X
export SDKROOT=$(xcrun --sdk macosx --show-sdk-path); H=$(cd "$SDKROOT/../../usr/lib/swift/host/plugins" && pwd); G=arm64-apple-macos26.0
python3 adapt.py; rm -rf out; o=out/kit; b=$o/OPDUnlockPlugin.bundle; a="$o/PIN Lock.app"; mkdir -p $b/Contents/MacOS "$a/Contents/MacOS"
C="clang++ -arch arm64 -mmacosx-version-min=26.0 -std=c++17 -fobjc-arc -O2 -Wall -Wextra -Werror -Isrc -Isrc/Plugin"; F="-framework Foundation -framework Security -framework IOKit -framework OpenDirectory"
P="-external-plugin-path $H#$T/usr/bin/swift-plugin-server"
$C src/opd-unlock-ctl.mm $F -framework ApplicationServices -o $o/opd-unlock-ctl & p1=$!
$C src/opd-unlockd.mm $F -framework CoreFoundation -framework SystemConfiguration -lbsm -o $o/opd-unlockd & p2=$!
$C -c src/Plugin/OPDUnlockMechanism.mm -o out/mech.o & p3=$!
swiftc -O -parse-as-library -whole-module-optimization -target $G $P -module-name OPDUnlockPlugin -emit-object src/Plugin/OPDPatternGridView.swift src/Plugin/OPDPinPadView.swift -o out/ui.o & p4=$!
swiftc -O -target $G $P app/main.swift -o "$a/Contents/MacOS/pin-lock" & p5=$!
$C test.cpp -framework Security -o out/test & p6=$!
for p in $p1 $p2 $p3 $p4 $p5 $p6; do wait $p; done; out/test
swiftc -target $G -Xlinker -bundle out/mech.o out/ui.o -framework Cocoa -framework SwiftUI -framework Combine -framework ImageIO -framework Security -framework IOKit -Xlinker -lc++ -o $b/Contents/MacOS/OPDUnlockPlugin
sed 's/local.pinlock/org.unixnu.OPDUnlockPlugin/;s/PIN Lock/OPDUnlockPlugin/;s/pin-lock/OPDUnlockPlugin/;s/APPL/BNDL/' app/Info.plist > $b/Contents/Info.plist
cp app/Info.plist "$a/Contents/"; cp src/org.unixnu.opd-unlockd.plist src/restore_authdb.sh app/local.pinlock.agent.plist $o/
plutil -lint -s $o/*.plist $b/Contents/Info.plist "$a/Contents/Info.plist"; bash -n $o/restore_authdb.sh
cp install.sh $o/; for x in $o/opd-unlock-ctl $o/opd-unlockd $b "$a"; do codesign -f -s - "$x" 2>/dev/null; codesign --verify --strict "$x"; done
"$a/Contents/MacOS/pin-lock" --test; COPYFILE_DISABLE=1 tar czf out/pin-lock.tgz -C out kit; ls -l out/pin-lock.tgz

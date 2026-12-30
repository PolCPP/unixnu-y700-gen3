#!/bin/sh
# Builds Turn Screen.app with its Control Center extension, and turn-screen.tgz. The extension's packaging is after the OPPO Pad Mini project.
cd "$(dirname "$0")" && set -e
X=/Applications/Xcode.app/Contents/Developer; T=$X/Toolchains/XcodeDefault.xctoolchain; export DEVELOPER_DIR=$X
export SDKROOT=$(xcrun --sdk macosx --show-sdk-path); H=$(cd "$SDKROOT/../../usr/lib/swift/host/plugins" && pwd); G=arm64-apple-macos26.0
b="Turn Screen.app"; e="$b/Contents/PlugIns/TurnScreenControls.appex"; rm -rf "$b" out; mkdir -p out "$b/Contents/MacOS" "$e/Contents/MacOS" "$e/Contents/Resources"
cp Info.plist "$b/Contents/"; cp controls-Info.plist "$e/Contents/Info.plist"
swiftc -O -target $G main.swift charge.swift -o "$b/Contents/MacOS/turn-screen" &
echo '["AppIntent","SetValueIntent","ControlConfigurationIntent","AppEntity","AppEnum","AppShortcutsProvider","ControlWidget","Widget","WidgetBundle"]' > out/protocols.json
swiftc -O -parse-as-library -target $G -external-plugin-path "$H#$T/usr/bin/swift-plugin-server" -application-extension -module-name TurnScreenControls \
  -Xfrontend -const-gather-protocols-file -Xfrontend out/protocols.json -Xfrontend -emit-const-values-path -Xfrontend out/controls.swiftconstvalues \
  controls.swift -Xlinker -e -Xlinker _NSExtensionMain -o "$e/Contents/MacOS/TurnScreenControls"
wait; echo "$PWD/controls.swift" > out/sources; echo "$PWD/out/controls.swiftconstvalues" > out/values
$T/usr/bin/appintentsmetadataprocessor --output "$e/Contents/Resources" --toolchain-dir $T --module-name TurnScreenControls --sdk-root "$SDKROOT" --xcode-version 27A200c \
  --platform-family macOS --deployment-target 26.0 --target-triple $G --source-file-list out/sources --swift-const-vals-list out/values \
  --binary-file "$e/Contents/MacOS/TurnScreenControls" --force --no-app-shortcuts-localization > out/metadata.log 2>&1 || { tail -5 out/metadata.log; exit 1; }
[ -d "$e/Contents/Resources/Metadata.appintents" ] || { echo "no metadata"; tail -5 out/metadata.log; exit 1; }
plutil -lint -s Info.plist controls-Info.plist controls.entitlements local.turnscreen.auto.plist
codesign -f -s - --entitlements controls.entitlements "$e"; codesign -f -s - "$b"; codesign --verify --strict --deep "$b"; "$b/Contents/MacOS/turn-screen" --test
COPYFILE_DISABLE=1 tar czf turn-screen.tgz "$b" local.turnscreen.auto.plist; ls -l turn-screen.tgz

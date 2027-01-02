#!/bin/sh
# Takes fingers away from the keyboard without telling it, and looks that nothing stays held: test/stuck.sh [folder of other sources]. Also that it stands at its place after being shown and hidden in quick turns. Shows no window, sends no key.
T=$(cd "$(dirname "$0")" && pwd); cd "${1:-$T/..}" && set -e; export SDKROOT=$(DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer xcrun --sdk macosx --show-sdk-path)
W=$(mktemp -d "${TMPDIR:-/tmp}/touch-keyboard-stuck.XXXXXX"); mkdir "$W/app"; python3 -I port.py src "$W/app"; cp app/Core.swift app/Scale.swift own/*.swift "$W/app/"
# The same sources with open doors, and with stand-ins for what would reach the user of this Mac
sed -E -i '' -e 's/^( *)private ([^(])/\1\2/; s/\.orderFrontRegardless\(\)/.testFront()/; s/UserDefaults\.standard/testDefaults/g; s/DistributedNotificationCenter\.default\(\)/testCenter/g' \
  -e 's/func resumeAudio\(\) \{.*/func resumeAudio() {}/; s/AXIsProcessTrusted\(\)/false/g; s/IsSecureEventInputEnabled\(\)/false/g' "$W"/app/*.swift
swiftc -Onone -target arm64-apple-macos26.0 "$W"/app/*.swift -o "$W/stuck" "$T/stuck/main.swift" > "$W/log" 2>&1 || { grep -A4 "error:" "$W/log"; exit 1; }
for p in 0 1 2 3; do "$W/stuck" $p 4 > "$W/$p" 2>&1 & done; wait
grep -hv "^[0-9]* cases" "$W"/[0-3] | sort -t "|" -k 2; cat "$W"/[0-3] | awk '/^[0-9]+ cases/ { c += $1; b += $3; n++ } END { print c " cases, " b " wrong" (n == 4 ? "" : ", a part ended early"); exit b > 0 || n != 4 }'

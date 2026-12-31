#!/bin/sh
# Draws the keyboard for several screens into one picture, without showing it: ./sizetest.sh OUT.png
cd "$(dirname "$0")" && set -e; export SDKROOT=$(DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer xcrun --sdk macosx --show-sdk-path)
swiftc -Onone -target arm64-apple-macos26.0 app/OPD*.swift app/Scale.swift app/Bridge.swift app/Core.swift own/*.swift sizetest/main.swift -o sizetest/sizetest 2>&1 | grep error: || sizetest/sizetest "$1"

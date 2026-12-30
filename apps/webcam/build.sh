#!/bin/zsh
# build.sh - webcam/out/tb321fu-webcam for the tablet: arm64e with 4 KiB pages, signed ad hoc; its code hash (printed) must be in the tablet's trust cache.
# No SVE: the cores have it, macOS does not switch it on.
set -e; cd ${0:A:h}; mkdir -p out
xcrun clang -target arm64e-apple-macos14.0 -mcpu=cortex-a720+nosve+nosve2 -O3 -Wall -Wextra -Werror -fobjc-arc -Wl,-segalign,0x1000 main.m camera.c picture.c focus.c -framework Foundation -framework IOUSBHost -framework IOKit -o out/tb321fu-webcam
codesign --force --sign - --pagesize 4096 --identifier org.unixnu.tb321fu.webcam --entitlements webcam.entitlements out/tb321fu-webcam 2>/dev/null
codesign -dvvv out/tb321fu-webcam 2>&1 | sed -n 's/^CDHash=//p'

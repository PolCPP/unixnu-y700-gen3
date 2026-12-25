#!/bin/zsh
# dual.sh - pack the newest stage-7p image with the start menu and the tablet's own Android kernel: ws/out/stage-dual (macOS first) and ws/out/stage-dualandroid (Android first).
# Holds the chip id and Apple's kernel: never share the images.
set -e -o pipefail; cd ~/unixnu-tb321fu; . ./env.sh
for o in macos android; do T=ws/out/stage-dual${o#macos}; mkdir -p $T
  python3 ws/device/scripts/pack-tb321fu-dualboot.py --stock-boot tablet/boot_a --macos ws/out/stage-7p/boot.img --output $T/boot.img --default-os $o --timeout-ms 5000 > $T/pack.log 2>&1 || { tail -3 $T/pack.log; exit 1; }
  shasum -a 256 $T/boot.img | cut -c1-64 > $T/boot.sha256; grep headroom $T/pack.log; done; echo "dual READY"

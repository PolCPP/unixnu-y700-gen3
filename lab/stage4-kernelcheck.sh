#!/bin/zsh
# Assemble + check the stage 4 (RAM only, no storage) image. Sends nothing to the tablet.
set -e
B=$HOME/unixnu-tb321fu; W=$B/ws; O=macos-27.3-26C5035r; K=$W/UniXNU/out/tb321fu/$O/tb321fu_macos
. $B/env.sh; cd $W/UniXNU; mkdir -p $W/out/kernel $W/out/stage4; T=$W/out/stage4
echo "== kernel check"; cp $K/kernel/kernel.macho $K/kernel/kernel.json $W/out/kernel/
cp $K/tree/build/tb321fu-source-storage/{root-policies.bin,report.json} $W/out/kernel/ 2>/dev/null || ls $K/tree/build/tb321fu-source-storage
python3 $W/device/scripts/check-tb321fu-kernel.py $W/out/kernel/kernel.macho --policies $W/device/scripts/policies/26C5035r

#!/bin/zsh
# Compile only the sound archive, into the last kernel's build tree.
B=$HOME/unixnu-tb321fu; . $B/env.sh; T=$B/ws/UniXNU/out/tb321fu/macos-27.3-26C5035r/tb321fu_macos/tree
cp $B/ws/device/scripts/build-tb321fu-audio.py $T/scripts/; cd $T
export UNIXNU_DEVICE=$B/ws/device UNIXNU_IPSW_BUILD=26C5035r UNIXNU_XNU_ARCH=arm64e UNIXNU_XNU_TARGET=macosx UNIXNU_IOS_VERSION=27.0
s=$(date +%s); python3 scripts/build-tb321fu-audio.py 2>&1 | grep -v '^CMD\|^RECORD' | tail -${1:-40} | cut -c1-900; echo $(( $(date +%s)-s ))s

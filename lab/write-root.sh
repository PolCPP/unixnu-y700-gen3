#!/bin/zsh
# TWRP only: copy the macOS root image to the partition named "unixnu" and nothing else, then read it back.
set -e
A=(~/Library/Android/sdk/platform-tools/adb -s ${TB321FU_SERIAL:?the serial number fastboot shows}); I=~/unixnu-tb321fu/ws/UniXNU/out/tb321fu/macos-27.3-26C5035r/tb321fu_macos/userdata/userdata-root.img
N=17603493888; H=35b1c581c7074c626b4b3750af93901a988425e42671f1aaeafd7fd6e13de199
[ "$(stat -f %z $I)" = $N ]; [ "$($A get-state)" = recovery ]
D=$($A shell readlink -f /dev/block/by-name/unixnu); [ "$D" = /dev/block/sda17 ] || { echo "unixnu is $D; stopping"; exit 1; }
[ "$($A shell cat /sys/class/block/sda17/start)" = $((34670336*8)) ] && [ "$($A shell cat /sys/class/block/sda17/size)" = $((26214651*8)) ] || { echo "unixnu has the wrong position or size; stopping"; exit 1; }
[ -z "$($A shell 'grep sda17 /proc/mounts || true')" ]
s=$(date +%s); $A exec-in "cat > /dev/block/by-name/unixnu" < $I; while $A shell "pidof cat >/dev/null"; do sleep 1; done; $A shell sync; echo "copied in $(( $(date +%s)-s ))s"
R=$($A shell "echo 3 > /proc/sys/vm/drop_caches; head -c $N /dev/block/by-name/unixnu | sha256sum" | cut -c1-64); [ "$R" = $H ] && echo "macOS copy VERIFIED" || { echo "copy differs: $R"; exit 1; }

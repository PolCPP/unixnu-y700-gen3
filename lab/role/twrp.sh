#!/bin/zsh
# twrp.sh ARGS - from a running macOS or fastboot: go to TWRP, run tablet.py ARGS, go back to fastboot.
cd ~/unixnu-tb321fu; P=~/Library/Android/sdk/platform-tools; fb() { for i in {1..100}; do $P/fastboot devices | grep -q ${TB321FU_SERIAL:?the serial number fastboot shows} && return 0; sleep 1; done; echo "no fastboot"; exit 1; }
$P/fastboot devices | grep -q ${TB321FU_SERIAL:?the serial number fastboot shows} || { timeout 15 ./t.sh 'sync; sleep 1; sync'; python3 remote.py restart > /dev/null; }
fb; $P/fastboot -s ${TB321FU_SERIAL:?the serial number fastboot shows} reboot recovery; for i in {1..120}; do [ "$($P/adb -s ${TB321FU_SERIAL:?the serial number fastboot shows} get-state 2>/dev/null)" = recovery ] && break; sleep 1; done; sleep 12
(cd role; python3 tablet.py $@); r=$?; $P/adb -s ${TB321FU_SERIAL:?the serial number fastboot shows} reboot bootloader; sleep 4; fb; echo "TWRP DONE $r"

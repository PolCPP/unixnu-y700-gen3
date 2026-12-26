#!/bin/zsh
# run.sh STAGE [console seconds] [wait seconds] - load a checked stage image into memory and record its console. Never flashes.
F=$HOME/Library/Android/sdk/platform-tools; B=$HOME/unixnu-tb321fu; S=${TB321FU_SERIAL:?the serial number fastboot shows}; T=$B/ws/out/stage-$1; I=$T/boot.img; L=${2:-290}; D=$B/ws/out/run-${1/#dual*/7p}-$(date +%H%M%S)
[ "$(shasum -a 256 $I | cut -c1-64)" = "$(cat $T/boot.sha256)" ] || { echo "image changed"; exit 1; }
mkdir -p $D; if $F/adb devices | grep -qE "^$S.(device|recovery)"; then $F/adb -s $S reboot bootloader; fi
for i in {1..60}; do $F/fastboot devices | grep -q $S && break; sleep 1; done
$F/fastboot devices | grep -q $S || { echo "tablet not visible in fastboot; nothing sent"; exit 1; }
# a transfer that broke off leaves fastboot waiting for the rest and deaf to everything else; tools/fbunstick.m fills it up with zeros
timeout 6 $F/fastboot -s $S getvar product 2>&1 | grep -q kirby || timeout 40 $B/tools/fbunstick
[ "$($F/fastboot -s $S getvar product 2>&1 | awk '/^product/{print $2}')" = kirby ] || { echo "wrong product; nothing sent"; exit 1; }
python3 $B/console.py $D $L > $D/capture.txt & c=$!
s=$(date +%s); $F/fastboot -s $S boot $I > $D/fastboot.txt 2>&1 || { cat $D/fastboot.txt; kill $c; exit 1; }
sleep 15; for i in $(seq 1 $((L-20))); do $F/fastboot devices | grep -q $S && { echo "back in fastboot after $(( $(date +%s)-s ))s"; break; }; sleep 1; done
kill $c 2>/dev/null; cat $D/capture.txt; wc -l $D/console.log; echo $D

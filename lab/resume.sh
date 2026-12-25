#!/bin/zsh
# resume.sh - when the tablet is back in fastboot: is it healthy, then start macOS with the grown disk and open Terminal.
cd ~/unixnu-tb321fu; P=~/Library/Android/sdk/platform-tools; $P/fastboot devices | grep -q ${TB321FU_SERIAL:?the serial number fastboot shows} || { echo "tablet not in fastboot"; exit 1; }
for v in product current-slot slot-successful:a slot-unbootable:a unlocked battery-voltage; do $P/fastboot getvar $v 2>&1 | head -1; done
ls -la ~/Backups/tb321fu-2026-12-23/macos-store-index-2026-12-25.bin || exit 1
rm -f ws/out/start.log; STAGE=${STAGE:-dual} nohup ./start-macos.sh > ws/out/start.log 2>&1 &
for i in {1..300}; do grep -q "macOS is up" ~/unixnu-tb321fu/ws/out/start.log 2>/dev/null && break; sleep 1; done; tail -2 ~/unixnu-tb321fu/ws/out/start.log
cd ~/unixnu-tb321fu; L=$(ls -dt ws/out/run-*-[0-9]* | head -1)/console.log; echo $L; grep -aiE "adopted|store holds|extension|shngmovd|panic" $L | tail -8

#!/bin/zsh
# androidtest.sh - start Android through the newest menu image, from memory, see that it is up, go back to fastboot.
cd ~/unixnu-tb321fu; P=~/Library/Android/sdk/platform-tools; S=${TB321FU_SERIAL:?the serial number fastboot shows}
fb() { for i in {1..100}; do $P/fastboot devices | grep -q $S && return 0; sleep 1; done; echo "NO FASTBOOT"; exit 1; }
$P/fastboot devices | grep -q $S || { timeout 15 ./t.sh 'sync; sleep 1; sync'; pkill -f start-macos.sh; python3 remote.py restart > /dev/null; fb; }
# A tablet the cable switched on is told to show the charging screen; a fresh fastboot screen forgets that.
$P/fastboot -s $S reboot bootloader > /dev/null 2>&1; sleep 5; fb
$P/fastboot -s $S boot ws/out/stage-dualandroid/boot.img 2>&1 | tail -1; t=$(date +%s)
for i in {1..150}; do [ "$($P/adb -s $S shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break; sleep 1; done
echo "after $(( $(date +%s) - t )) s: boot_completed $($P/adb -s $S shell getprop sys.boot_completed), $($P/adb -s $S shell getprop ro.build.display.id)"; sleep 8
$P/adb -s $S shell 'df -h /data | tail -1; dumpsys window | grep -m1 mCurrentFocus; ls /dev/block/by-name | wc -l'
$P/adb -s $S shell 'dumpsys display' > ws/out/android-display.txt 2>&1; $P/adb -s $S shell 'dumpsys SurfaceFlinger | grep -iE "nits|hdr" | head -20; settings get system screen_brightness; settings get system screen_brightness_mode; ls -d /sys/class/backlight/*; cat /sys/class/backlight/*/max_brightness /sys/class/backlight/*/brightness; find /vendor/etc /odm/etc /product/etc -iname "*display*" 2>/dev/null | head' > ws/out/android-light.txt 2>&1
$P/adb -s $S reboot bootloader; sleep 5; fb; echo "ANDROID DONE"

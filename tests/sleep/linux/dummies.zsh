#!/bin/zsh
# dummies.zsh SPEC... - each on a fresh recovery: SPEC = letters v(ideo) c(amera) w(ifi) e(ncryption) g(raphics) that get a placeholder driver, 0 none,
# s = screen off first, t = wait 90 s first. Then the three roads off for 5 and 50 ms. A freeze comes back to fastboot (arm.ko, dump mode off).
B=~/unixnu-tb321fu/bench/sleep-ref/bisect; W=~/unixnu-tb321fu/ws/bisect; P=~/Library/Android/sdk/platform-tools; A=$P/adb; F=$P/fastboot
cat > /tmp/du.sh <<'X'
echo 0 > /sys/module/qcom_dload_mode/parameters/download_mode 2>/dev/null; echo 0 > /sys/kernel/dload/emmc_dload 2>/dev/null; echo 0 > /sys/kernel/dload/dload_mode 2>/dev/null
insmod /tmp/arm.ko; D=/sys/devices/platform/soc
case $1 in *t*) sleep 90;; esac
case $1 in *s*) for b in /sys/class/backlight/*; do echo 0 > $b/brightness; done; echo 4 > /sys/class/graphics/fb0/blank 2>/dev/null; sleep 2;; esac
for x in v:aa00000.qcom,vidc c:ac13000.qcom,cam-cpas w:b0000000.qcom,cnss-kiwi e:1de0000.qcedev g:3d00000.qcom,kgsl-3d0; do k=${x%%:*}; d=${x#*:}
 case $1 in *$k*) echo snd-soc-dummy > $D/$d/driver_override; echo $d > /sys/bus/platform/drivers_probe; [ -e $D/$d/driver ] && echo "bound $k" >> /tmp/du.txt;; esac; done
sleep 1; for i in $D/*interconnect*; do echo "sync ${i##*/} $(cat $i/state_synced)"; done >> /tmp/du.txt
U=$D/a600000.ssusb/mode; echo none > $U; sleep 3; for c in 1 2 3 4 5 6 7; do echo 0 > /sys/devices/system/cpu/cpu$c/online; done; sleep 1
insmod /tmp/roads5.ko; sleep 1; insmod /tmp/roads50.ko; sleep 1; for c in 1 2 3 4 5 6 7; do echo 1 > /sys/devices/system/cpu/cpu$c/online; done
dmesg | grep -E "roads:|arm:" >> /tmp/du.txt; echo peripheral > $U; echo done >> /tmp/du.txt
X
for s in "$@"; do
  $F devices | grep -q fast && $F reboot recovery >/dev/null 2>&1 || $A reboot recovery; sleep 14; for i in {1..60}; do $A devices | grep -q recovery && break; sleep 1; done; sleep 4
  $A push $W/arm.ko $W/roads5.ko $W/roads50.ko /tmp/du.sh /tmp/ >/dev/null 2>&1; $A shell "nohup setsid sh /tmp/du.sh $s > /tmp/du.out 2>&1 < /dev/null & sleep 1"; t=$SECONDS; r="gone, not back"; sleep 5
  while (( SECONDS - t < 230 )); do $F devices | grep -q fast && { r="FROZE"; break; }; [[ -n "$($A shell 'grep done /tmp/du.txt 2>/dev/null' 2>/dev/null)" ]] && { r="survived"; $A shell cat /tmp/du.txt > /tmp/du-$s.txt; $A shell cat /tmp/du.out >> /tmp/du-$s.txt; break; }; sleep 1; done
  echo "$s: $r $(date +%T)"; [[ $r = gone* ]] && break
done; echo DUEND

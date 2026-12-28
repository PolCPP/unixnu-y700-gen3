# linroads.zsh MS... : fresh recovery, dummies bound, usb off, one cpu, then the module once per MS
S=${0:a:h}/module; P=~/Library/Android/sdk/platform-tools; A=$P/adb
$P/fastboot devices | grep -q fast && $P/fastboot reboot recovery >/dev/null 2>&1 || $A reboot recovery; sleep 12
for i in {1..90}; do $A devices | grep -q recovery && break; sleep 1; done; sleep 5
$A shell 'mount -t debugfs d /sys/kernel/debug 2>/dev/null; echo 1 > /proc/sys/kernel/kptr_restrict; grep phys= /proc/vmallocinfo' > ~/unixnu-tb321fu/ws/out/ref/vmalloc.txt
for m in "$@"; do $S/mk.sh $m >/dev/null || exit 1; $A push $S/roads.ko /tmp/roads-$m.ko >/dev/null 2>&1; done
$A push ~/unixnu-tb321fu/bench/sleep-ref/ref5.sh /tmp/ >/dev/null 2>&1
cat > /tmp/lr.sh <<X
sh /tmp/ref5.sh > /tmp/ref5.out 2>&1; U=/sys/devices/platform/soc/a600000.ssusb/mode; echo none > \$U; sleep 3
for c in 1 2 3 4 5 6 7; do echo 0 > /sys/devices/system/cpu/cpu\$c/online; done; sleep 1
for m in $*; do insmod /tmp/roads-\$m.ko; sleep 1; done
for c in 1 2 3 4 5 6 7; do echo 1 > /sys/devices/system/cpu/cpu\$c/online; done
dmesg | grep roads: > /tmp/lr.txt; echo peripheral > \$U; echo done >> /tmp/lr.txt
X
$A push /tmp/lr.sh /tmp/lr.sh >/dev/null 2>&1; $A shell '(setsid sh /tmp/lr.sh > /tmp/lr.out 2>&1 &)'; echo "started $(date +%T)"; sleep 8
for i in {1..100}; do $P/fastboot devices | grep -q fast && { echo "FASTBOOT: it froze $(date +%T)"; break; }; $A devices | grep -q recovery && $A shell 'grep -q done /tmp/lr.txt' 2>/dev/null && { $A shell cat /tmp/lr.txt; echo "back $(date +%T)"; break; }; sleep 1; done
echo LREND

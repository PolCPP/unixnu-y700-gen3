#!/bin/zsh
# find.zsh - which of Linux's drivers makes the three roads safe to switch off? Controls first, then halving.
cd ~/unixnu-tb321fu/bench/sleep-ref/bisect; W=~/unixnu-tb321fu/ws/bisect; X=(-qcom-dload-mode.ko -gh_virt_wdt.ko -qcom_wdt_core.ko -qcom-reboot-reason.ko -reboot-mode.ko -qcom-pon.ko -core_hang_detect.ko -dmesg_dumper.ko)
go() { python3 make.py $W/x.img "${@:2}" > /dev/null || { echo "no image"; return 2; }; r=$(zsh ./run.zsh $W/x.img); s=$(echo $r | grep -oE "after [0-9]+" | grep -oE "[0-9]+$" | head -1); echo "$1: ${s:-never} s $(date +%T)"; [[ -n $s ]] || return 2; (( s < 21 )); }
roads=(@wait\ 1500 @alone /roads5.ko /roads50.ko @wait\ 200 @end)
P=~/Library/Android/sdk/platform-tools; for i in {1..3000}; do $P/fastboot devices | grep -q fast && break; $P/adb devices | grep -qE "device$|recovery" && { $P/adb reboot bootloader; sleep 8; }; sleep 2; done; echo "tablet here $(date +%T)"
go "hangs on purpose" /arm.ko @wait\ 200 @alone; [[ $? = 2 ]] && { echo FINDEND; exit; }
go "no drivers" /arm.ko $roads; a=$?; go "all drivers, no test" /arm.ko mod283 $X @wait\ 1500 @alone @end; [[ $? = 0 ]] || { echo FINDEND; exit; }
go "all drivers" /arm.ko mod283 $X $roads; b=$?; [[ $a = 1 && $b = 0 ]] || { echo "nothing to halve: none $a, all $b"; echo FINDEND; exit; }
lo=0 hi=283; while (( hi - lo > 1 )); do m=$(( (lo + hi) / 2 )); go "first $m drivers" /arm.ko mod$m $X $roads; c=$?; [[ $c = 2 ]] && break; (( c )) && lo=$m || hi=$m; done
SHOW=@show python3 make.py $W/x.img @end | sed -n "$((lo + 1)),${hi}p"; echo FINDEND

D=/sys/kernel/debug; T=/sys/kernel/tracing; [ -d $T/events ] || T=$D/tracing; U=/sys/devices/platform/soc/a600000.ssusb/mode; O=/tmp/ref; mkdir -p $O; rm -f /tmp/ok
stats() { for f in cxsd aosd ddr apss adsp; do echo "== $f"; cat $D/qcom_stats/$f; done; cat $D/qcom_stats/ddr_stats; cat /sys/power/suspend_stats/success /sys/power/suspend_stats/fail /sys/power/suspend_stats/last_failed_dev; }
stats > $O/before.txt 2>&1
echo 0 > $T/tracing_on; echo 16384 > $T/buffer_size_kb; echo > $T/trace; ls $T/events | tr '\n' ' ' > $O/events.txt
for e in rpmh clk interconnect regulator power/suspend_resume power/device_pm_callback_start gdsc dcvsh; do [ -e $T/events/$e/enable ] && echo 1 > $T/events/$e/enable; done
echo none > $U; sleep 4
cat $D/clk/clk_summary > $O/clk-usbnone.txt; cat $D/interconnect/interconnect_summary > $O/icc-usbnone.txt; cat $D/regulator/regulator_summary > $O/reg-usbnone.txt
echo 1 > $T/tracing_on
echo 0 > /sys/class/rtc/rtc0/wakealarm; echo +15 > /sys/class/rtc/rtc0/wakealarm; date > $O/when.txt
echo mem > /sys/power/state 2> $O/err.txt; echo "rc $?" >> $O/err.txt; date >> $O/when.txt
echo 0 > $T/tracing_on; stats > $O/after.txt 2>&1; cat $T/trace > $O/trace.txt; dmesg | tail -400 > $O/dmesg.txt
echo peripheral > $U
i=0; while [ $i -lt 90 ]; do [ -f /tmp/ok ] && exit; sleep 1; i=$((i+1)); done; reboot bootloader

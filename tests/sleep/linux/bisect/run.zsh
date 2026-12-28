#!/bin/zsh
# run.zsh IMAGE... - start each image from memory and time its way back to fastboot: soon = the try was survived, late = it hung (watchdog 35 s), 12 s more = alive without an answer
P=~/Library/Android/sdk/platform-tools; F=$P/fastboot; cd ~/unixnu-tb321fu
back() { for i in {1..$1}; do $F devices | grep -q fastboot && return 0; sleep 0.5; done; return 1; }
$F devices | grep -q fastboot || { python3 remote.py stay 1 >/dev/null 2>&1 && python3 remote.py restart >/dev/null; $P/adb devices | grep -q recovery && $P/adb reboot bootloader; back 120 || { echo "not in fastboot"; echo RUNEND; exit 1; }; }
for x in "$@"; do $F boot $x > /tmp/run.log 2>&1 || { tail -2 /tmp/run.log; break; }; t=$(perl -MTime::HiRes -e 'printf "%.1f",Time::HiRes::time'); sleep 4
  back 460 && echo "${x:t}: back after $(perl -MTime::HiRes -e "printf '%.1f',Time::HiRes::time-$t") s" || { echo "${x:t}: not back after 230 s"; break; }; sleep 2; done; echo RUNEND

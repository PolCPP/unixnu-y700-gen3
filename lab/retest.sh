#!/bin/zsh
# retest.sh - restart the tablet into the image just packed (from memory, nothing written) and switch the new drivers on. Log: ws/out/testup.log
cd ~/unixnu-tb321fu; timeout 15 ./t.sh 'pkill -9 -f user-data-dir=/tmp/brave-test; sync; sleep 1; sync'
rm -f ws/out/testup.log ws/out/start.log; F=~/Library/Android/sdk/platform-tools/fastboot
# A sleeping tablet hears nothing: when no fastboot appears press its power button (which wakes it) and ask again.
for try in 1 2 3; do python3 remote.py restart > /dev/null; for i in {1..30}; do $F devices | grep -q ${TB321FU_SERIAL:?the serial number fastboot shows} && break 2; sleep 1; done; timeout 5 python3 remote.py button power; sleep 4; done
$F devices | grep -q ${TB321FU_SERIAL:?the serial number fastboot shows} || { echo "tablet did not restart" > ws/out/testup.log; exit 1; }
STAGE=dual ./resume.sh > ws/out/resume-now.log 2>&1 &
./testup.sh > ws/out/testup.log 2>&1

#!/bin/zsh
# retest.sh - restart the tablet into the image just packed (from memory, nothing written) and switch the new drivers on. Log: ws/out/testup.log
cd ~/unixnu-tb321fu; timeout 15 ./t.sh 'pkill -9 -f user-data-dir=/tmp/brave-test; sync; sleep 1; sync'
rm -f ws/out/testup.log ws/out/start.log; python3 remote.py restart > /dev/null
for i in {1..100}; do ~/Library/Android/sdk/platform-tools/fastboot devices | grep -q ${TB321FU_SERIAL:?the serial number fastboot shows} && break; sleep 1; done
STAGE=dual ./resume.sh > ws/out/resume-now.log 2>&1 &
./testup.sh > ws/out/testup.log 2>&1

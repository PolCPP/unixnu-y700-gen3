#!/bin/zsh
# freeze.sh GPULEVEL LLCC ROUNDS [names] - the job that froze the tablet (loads kept on the cached path), one named step at a time, so that the last line names the culprit.
cd ~/unixnu-tb321fu; [ "$2" = - ] || python3 remote.py set llcc $2; [ "$1" = - ] || python3 remote.py set gpu $1; sleep 1
for i in {1..$3}; do timeout 75 ./t.sh "NAMES=1 NM_AIR_STRETCHES=${S:-0} NATIVE_METAL_DISABLE_DISK_CACHE=1 ~/tools/power ${@:4} 2>&1" > ws/out/freeze.log 2>&1; r=$?; grep -vc '^>' ws/out/freeze.log; [ $r = 0 ] || { echo "ROUND $i: no answer ($r); last:"; tail -2 ws/out/freeze.log; break; }; done
ping -c1 -t2 ${TABLET:?the address of the tablet} > /dev/null && echo alive || echo GONE

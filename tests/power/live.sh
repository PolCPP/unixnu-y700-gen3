#!/bin/zsh
# live.sh GPULEVEL LLCC NAME [VAR=VALUE...] - one run of ~/tools/window on the tablet, every line kept here as it comes, so that the last one names what stopped the tablet
cd ~/unixnu-tb321fu; [ "$2" = - ] || python3 remote.py set llcc $2 > /dev/null; [ "$1" = - ] || python3 remote.py set gpu $1 > /dev/null; sleep 1
log=ws/out/live-$3.log; echo "$(date +%T) gpu $1 llcc $2 ${@:4}" | tee -a ws/out/isolate.log > $log
timeout ${LIMIT:-45} ssh -F rsh/conf -o ServerAliveInterval=2 -o ServerAliveCountMax=3 tab "env NM_AIR_STRETCHES=0 ${@:4} ~/tools/window ${EACH:-0.4}" >> $log 2>&1; r=$?
tail -${SHOW:-3} $log; ping -c1 -t2 ${TABLET:?the address of the tablet} > /dev/null && s=alive || s=FROZE; echo "   $s ($r) after: $(tail -1 $log)" | tee -a ws/out/isolate.log

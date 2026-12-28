#!/bin/zsh
# keepfind.sh KEEP... - with SN2 let go: which requests must stay (`set keep`) so that the tablet comes back? The given ones are known to be enough together; halves
# them until few are left. A fresh start each time (a second sleep while somebody is logged in often does not begin). Kept in ws/out/keepfind.txt.
cd ~/unixnu-tb321fu; L=ws/out/keepfind.txt; echo "--- $(date +%T) $*" >> $L; r=
once() { FRESH=1 ./alarmtest.sh ${SUPPLY:-85} 9:${MASK:-2}:$1 > ws/out/keep-$1.log 2>&1
  if grep -aq "woke by" ws/out/keep-$1.log; then r=wakes; elif ~/Library/Android/sdk/platform-tools/fastboot devices | grep -q fastboot; then r=freeze; else r="no sleep"; fi
  echo "keep $1: $r $(grep -aoE 'the memory at [0-9]+ MHz before' ws/out/keep-$1.log | tail -1) $(grep -a 'the memory since' ws/out/keep-$1.log | tail -1 | sed 's/.*sleep://')" | tee -a $L; }
try() { for i in 1 2 3; do once $1; [[ $r != "no sleep" ]] && break; done; [[ $r = wakes ]]; }
sum() { local t=0 x; for x in $@; do (( t |= x )); done; echo $t; }
s=($@)
while (( $#s > 1 )); do h=$(( $#s / 2 )); a=($s[1,h]) b=($s[h+1,-1]); if try $(sum $a); then s=($a); elif try $(sum $b); then s=($b); else echo "needs some of $a and some of $b" | tee -a $L; exit 0; fi; done
echo "enough to keep: $s" | tee -a $L; echo "END $(date +%T)"

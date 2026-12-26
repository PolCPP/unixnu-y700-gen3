#!/bin/zsh
# crashlog.sh SECONDS - wait for the tablet in Android, fastboot or recovery, go to recovery and save the kernel's last messages (BootLog.c; reads only)
P=~/Library/Android/sdk/platform-tools; O=~/unixnu-tb321fu/ws/out/crash; mkdir -p $O; t=$(( $(date +%s) + ${1:-1200} )); asked=0
while [ $(date +%s) -lt $t ]; do
  S=$(perl -e 'alarm 4; exec @ARGV' $P/adb get-state 2>/dev/null); F=$(perl -e 'alarm 3; exec @ARGV' $P/fastboot devices 2>/dev/null | head -1)
  if [ "$S" = recovery ]; then
    sleep 3; N=$O/log-$(date +%H%M%S).bin
    $P/adb exec-out 'dd if=/dev/block/sda bs=4096 skip=60876795 count=33 2>/dev/null' > $N; ls -la $N
    python3 -I - $N <<'P'
import struct,sys
b=open(sys.argv[1],'rb').read(); print(b[:8], struct.unpack_from('<IIQQ8I6I',b,8))
n=struct.unpack_from('<IIQQ8I6I',b,8)[7]; open(sys.argv[1]+'.txt','wb').write(b[4096:4096+n]); print('text',n)
P
    tail -c 3500 $N.txt; exit
  fi
  [ "$S" = device ] && [ $asked = 0 ] && { echo "$(date +%T) Android"; for s in 1 2 3 4 5; do $P/adb shell cmd media_session volume --stream $s --set 0 >/dev/null 2>&1; done; $P/adb reboot recovery; asked=1; }
  [ -n "$F" ] && [ $asked = 0 ] && { echo "$(date +%T) fastboot"; perl -e 'alarm 10; exec @ARGV' $P/fastboot reboot recovery; asked=1; }
  sleep 2
done; echo "nothing"

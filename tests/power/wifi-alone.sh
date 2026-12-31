#!/bin/zsh
# wifi-alone.sh [S]   ON the tablet: Wi-Fi off, on, off, on with a power reading each time, into /tmp/wifi-watts.txt. The connection breaks meanwhile, so
# consumers.py starts it with nohup and fetches the file afterwards. Wi-Fi comes back however this ends; a second process sees to it after 150 s too.
s=${1:-11}; here=${0:A:h}; d=$(networksetup -listallhardwareports | awk '/Wi-Fi|AirPort/ { getline; print $2; exit }'); d=${d:-en0}
on() { networksetup -setairportpower $d on }
trap on EXIT; trap 'exit 1' INT TERM HUP
(sleep 150; networksetup -setairportpower $d on) < /dev/null > /dev/null 2>&1 &!
: > /tmp/wifi-watts.txt; sleep 2
for k in 1 2; do
  networksetup -setairportpower $d off > /dev/null 2>&1; [[ $(networksetup -getairportpower $d) = *Off* ]] || { echo "refused" >> /tmp/wifi-watts.txt; exit 1 }
  echo "B $($here/watts.sh 5 $s)" >> /tmp/wifi-watts.txt
  on; echo "A $($here/watts.sh 12 $s)" >> /tmp/wifi-watts.txt
done
echo done >> /tmp/wifi-watts.txt

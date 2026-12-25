#!/bin/zsh
# tget.sh REMOTE FILE - copy a file from the tablet (Terminal in front); each call has its own port, so no old listener answers
cd ~/unixnu-tb321fu; p=$((20000 + RANDOM % 20000)); ./tab.sh "(nc -l $p < $1 >/dev/null 2>&1 &)" 30 >/dev/null; sleep 0.5; nc -d ${TABLET:?the address of the tablet} $p > $2; ls -l $2

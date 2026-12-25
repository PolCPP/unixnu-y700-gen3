#!/bin/zsh
# openterm.sh - bring Terminal to the front on the tablet after a start and hook it up for tab.sh. Tries both landscape directions (ck.sh).
cd ~/unixnu-tb321fu; new() { ./tab.sh --new 2>/dev/null | grep -qE 'ready|done' && { echo Terminal is ready; exit 0; }; }
for i in {1..6}; do python3 remote.py key esc >/dev/null; sleep 1; (( i > 1 )) && { [ -f ws/out/flip ] && rm ws/out/flip || touch ws/out/flip; }
  ./ck.sh 1095 762 >/dev/null 2>&1; sleep 1; new; done
echo "Terminal not found: look with see.sh"; exit 1

#!/bin/zsh
# openterm.sh - bring Terminal to the front on the tablet after a start and hook it up for tab.sh
cd ~/unixnu-tb321fu; for i in 1 2 3 4; do python3 remote.py key cmd+space >/dev/null; sleep 1.5; python3 remote.py type "Terminal" >/dev/null; sleep 2; python3 remote.py key return >/dev/null; sleep 4; python3 remote.py key ctrl+c >/dev/null; sleep 0.5; ./tab.sh --new | grep ready && exit 0; sleep 5; done; exit 1

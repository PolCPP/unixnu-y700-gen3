#!/bin/zsh
# tab.sh "command" [seconds] - run a command in the tablet's front Terminal window and print its output through the USB console.
# Types only if Terminal answers Control-O first; elsewhere typed text renames files. In a new shell, look with see.sh, then: tab.sh --new
cd ~/unixnu-tb321fu; R=$(ls -td ws/out/run-7p-[0-9]*/ | head -1); m=Z$RANDOM
if [ "$1" = --new ]; then
  python3 remote.py type "clear; tellme() { echo TERMINAL-READY > /dev/console }; zle -N tellme; bindkey '^O' tellme" >/dev/null; python3 remote.py key return >/dev/null; sleep 1; set -- 'echo ready' 5
fi
n=$(grep -ac TERMINAL-READY $R/console.log); python3 remote.py key ctrl+o >/dev/null
for i in {1..15}; do [ $(grep -ac TERMINAL-READY $R/console.log) -gt $n ] && break; sleep 0.2; done
[ $(grep -ac TERMINAL-READY $R/console.log) -gt $n ] || { echo "Terminal is not in front: nothing typed"; exit 1; }
python3 remote.py type "clear; ( $1 ; echo done ) 2>&1 | sed 's/^/$m /' > /dev/console" >/dev/null; python3 remote.py key return >/dev/null
for i in {1..${2:-20}}; do grep -q "$m done" $R/console.log && break; sleep 1; done; grep -a "$m " $R/console.log | sed "s/^.*$m //"

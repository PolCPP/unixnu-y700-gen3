#!/bin/zsh
# again.sh - restart the tablet into the newest stage-dual image from memory, wait for macOS, bring the temporary shell back
cd ~/unixnu-tb321fu; ./t.sh sync 2>/dev/null; pkill -f start-macos.sh; pkill -f "run.sh dual"; pkill -f console.py; ssh -F rsh/conf -O exit tab 2>/dev/null; sleep 1
(STAGE=dual nohup ./start-macos.sh > ws/out/start.log 2>&1 &); sleep 2; for i in {1..1000}; do grep -q "macOS is up" ws/out/start.log && break; sleep 1; done; tail -1 ws/out/start.log
# the tablet asks for the PIN first: type nothing before somebody has logged in (pboard is the first program of the desktop in the record)
C=$(ls -td ws/out/run-7p-*/console.log | head -1); echo "waiting for the PIN"; for i in {1..600}; do grep -aq "in process pid [0-9]*, pboard" $C && break; sleep 1; done; sleep 15
grep -aq "in process pid [0-9]*, pboard" $C || { echo "nobody logged in"; exit 1; }
# only when both are in the same network: typing is of no use otherwise (Spotlight's first answer to a hasty "terminal" was a place in Maps)
A=$(grep -aoE "en0 address [1-9][0-9.]+" $C | tail -1 | awk '{print $3}'); M=$(ipconfig getifaddr en0)
[[ -n $A && ${A%.*} = ${M%.*} ]] || { echo "ready; tablet ${A:-without address}, Mac ${M:-without address}: cable only, nothing typed"; exit 0; }
[[ -n $TYPE ]] || { echo "ready, nothing typed (TYPE=1 types without looking what is in front)"; exit 0; }
for i in 1 2; do ./t.sh true 2>/dev/null && break; python3 remote.py key cmd+space; sleep 3; python3 remote.py type Terminal.app; sleep 5; python3 remote.py key return; sleep 4; ./tab.sh --new 2>&1 | tail -1; ./tab.sh '/usr/sbin/sshd -f ~/.rsh/conf -E ~/.rsh/log' 5; ssh -F rsh/conf -O exit tab 2>/dev/null; sleep 2; done; ./t.sh uptime || echo "no connection over Wi-Fi; the cable is enough"; exit 0

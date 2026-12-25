#!/bin/zsh
# testup.sh - after a test start: wait for macOS, open the temporary shell, then switch the new drivers on and show what each said.
cd ~/unixnu-tb321fu
for i in {1..170}; do grep -q "macOS is up" ws/out/start.log 2>/dev/null && [ ws/out/start.log -nt ws/out/kernel-now.log ] && break; sleep 1; done
sleep 22
for i in {1..40}; do ping -c1 -t1 ${TABLET:?the address of the tablet} > /dev/null 2>&1 && break; sleep 1; done
for try in 1 2 3; do
  timeout 6 ./t.sh true 2>/dev/null && break
  timeout 30 ./see.sh up key:cmd+space wait:2 "type:terminal" wait:1 key:return wait:2 key:cmd+n wait:2 "type:/usr/sbin/sshd -f ~/.rsh/conf -E ~/.rsh/log" key:return wait:2 > /dev/null
done
timeout 12 ./t.sh 'uptime; ps -Aro pcpu,time,comm | head -14; ps -AMo stat= | cut -c1 | sort | uniq -c' > ws/out/load.log 2>&1
timeout 6 ./t.sh uptime || { echo "no shell"; exit 1; }
python3 remote.py set cover 1 > /dev/null   # the rest switches itself on (Tb321fuExtras.c)
L=$(ls -td ws/out/run-7p-* | head -1)/console.log
for i in {1..60}; do grep -qa 'tb321fu usual settings' $L && break; sleep 1; done; sleep 12
grep -aE 'tb321fu (usual|video: (level|clip|clocks|rate)|ufs: mode|light: [0-9]|cover: pin)|panic' $L | tail -20 | cut -c1-150
echo UP

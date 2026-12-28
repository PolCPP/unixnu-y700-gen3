#!/bin/zsh
# start-macos.sh - start macOS on the tablet from memory over the USB cable and keep it running while this script runs.
# Writes nothing to the tablet's partitions. Stop with Ctrl+C: the tablet goes back to its fastboot screen within 40 minutes.
cd ~/unixnu-tb321fu || exit 1
python3 remote.py stay 1 2>&1 | grep -q "not running" || { echo "restarting the tablet"; python3 remote.py restart
  # a sleeping tablet hears nothing; it obeys once somebody wakes it. Ask it nothing else meanwhile: "stay" would take the restart back.
  for i in {1..900}; do ~/Library/Android/sdk/platform-tools/fastboot devices | grep -q ${TB321FU_SERIAL:?the serial number fastboot shows} && break; (( i == 60 )) && echo "still not in fastboot: asleep? press its power button"
    (( i % 60 )) || python3 remote.py restart 2>/dev/null; sleep 1; done; }   # said to a sleeping tablet it can get lost: once a minute again
./run.sh ${STAGE:-7p} ${1:-43200} & r=$!; caffeinate -i -m -s -w $r &  # keeps this Mac awake as long as the tablet needs it
trap 'kill $r 2>/dev/null; pkill -P $r 2>/dev/null; exit' INT TERM EXIT
echo "starting macOS (about 2 minutes)"; up=0; miss=0; sleep 45  # the old session still answers while the tablet restarts
while kill -0 $r 2>/dev/null; do
  if python3 remote.py stay 40 2>&1 | grep -q "not running"; then
    # a sleeping tablet does not answer; macOS stops counting its time left while it sleeps
    (( up && ++miss == 5 )) && echo "no answer since $(date +%T): the tablet sleeps or has restarted"; (( miss >= 2400 )) && break; sleep 3
  else (( up )) || echo "macOS is up, $(date +%T)"; up=1; miss=0
    for i in {1..60}; do kill -0 $r 2>/dev/null || break; sleep 10; done
  fi
done

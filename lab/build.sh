#!/bin/zsh
# build.sh - kernel, then the image for starting from memory; again when only the network failed. Ends with "BUILD END" in ws/out/pack-now.log.
cd ~/unixnu-tb321fu; for t in 1 2 3; do (RATE=120 ./kernel.sh > ws/out/kernel-now.log 2>&1 && RATE=120 ./pack-metal.sh && ./dual.sh) > ws/out/pack-now.log 2>&1; grep -q "dual READY" ws/out/pack-now.log && break; grep -qE "URLError|timed out" ws/out/kernel-now.log || break; sleep 5; done; echo "BUILD END tries $t" >> ws/out/pack-now.log
grep -n "error:" ws/out/kernel-now.log | head; tail -1 ws/out/kernel-now.log; tail -2 ws/out/pack-now.log; shasum -a 256 ws/out/stage-dual/boot.img

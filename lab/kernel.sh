#!/bin/zsh
# Rebuild the kernel, run its check, and collect the files the stages need.
B=$HOME/unixnu-tb321fu; W=$B/ws; . $B/env.sh; cd $W/UniXNU; s=$(date +%s)
python3 ../device/scripts/check-tb321fu-asm.py drivers ../device/package || { echo "KERNEL NOT BUILT: assembly cut short"; exit 1; }
nice -n 5 ./unixnu build kernel -D ../device --os macos-27.3-26C5035r > ../kernel.log 2>&1 || { echo "KERNEL FAILED"; tail -12 ../kernel.log | cut -c1-400; exit 1; }
$B/stage4-kernelcheck.sh > ../kernelcheck.log 2>&1; K=$W/UniXNU/out/tb321fu/macos-27.3-26C5035r/tb321fu_macos
cp $K/tree/build/tb321fu-source-storage/report.json $W/out/kernel/source-storage.json
for t in fb-half-helpers fb-half-rate tb321fu-sound-report vmm-hide "native direct: on"; do strings -a $W/out/kernel/kernel.macho | grep -q "$t" || { echo "KERNEL LACKS $t (patches/gopframebuffer are applied by hand)"; exit 1; }; done
# The add-on drivers are compiled before the kernel, from its last records: after a change of its options they need a second build.
python3 $B/offs.py $W/out/kernel/kernel.macho _tasks_callout _task_act_iterate_wth_args | awk '{for(i=2;i<=NF;i++) f[NR]=f[NR]" "$i" "} END{split(f[2],o," "); exit !(length(o)==1 && index(f[1]," "o[1]" "))}' || { echo "KERNEL FAILED: drivers built with another thread layout, build again"; exit 1; }
echo "kernel ok after $(( $(date +%s)-s ))s, check $(tail -1 ../kernelcheck.log), $(shasum -a 256 $W/out/kernel/kernel.macho | cut -c1-16)"

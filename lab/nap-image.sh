#!/bin/zsh
# nap-image.sh NAME "MORE" ["SWAP"] - a start image without the menu for one nap test (Tb321fuNap.h): ws/out/nap/NAME.img; NAME s-...: all processors. Never share it.
cd ~/unixnu-tb321fu; W=$PWD/ws/out; mkdir -p $W/nap; S="smp=1:smp=0"; [[ $1 == s-* ]] && S=""; export RATE=120 SWAP="$S $3" MORE="$2"; . ./args.sh; A7dpu=${A7dpu/initproc-trace=1 crash-trace=1 /}; export TRUST=$W/trustcache/trustcache-surfaces.bin
NAP_TEST=1 OUT=stage-nap ./stage.sh 7p "autoreset=900 $A7dpu $MORE" $W/seed/data.dbr $W/addon/addon-surfaces.bin > $W/nap/$1.log 2>&1 && cp $W/stage-nap/boot.img $W/nap/$1.img && echo "$1 ready" || { tail -3 $W/nap/$1.log; exit 1; }

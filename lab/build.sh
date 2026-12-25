#!/bin/zsh
# build.sh [ARGS] - rebuild the kernel and, only if it passes its check, prepare the everyday start image (stage 7p).
cd ~/unixnu-tb321fu; ./kernel.sh > ws/build-result.txt 2>&1 || { cut -c1-300 ws/build-result.txt; echo "NOT STAGED"; exit 1; }
cut -c1-200 ws/build-result.txt; grep -q "check PASS" ws/build-result.txt || { echo "NOT STAGED"; exit 1; }
. ./args.sh; W=$PWD/ws/out; export TRUST=$W/trustcache/trustcache-surfaces.bin
./stage.sh 7p "autoreset=900 ${1:-$A7dpu}" $W/seed/data.dbr $W/addon/addon-surfaces.bin 2>&1 | tail -1

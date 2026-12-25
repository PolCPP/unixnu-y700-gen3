#!/bin/zsh
# pack-metal.sh - put the driver that build-metal.sh made into the add-on (addon-stay -> addon-surfaces) and the trust cache, then stage 7p.
set -e; cd ~/unixnu-tb321fu; W=$PWD/ws/out; M=$PWD/ws/nmbuild/out/metal; B=GPUBundles/NativeAdrenoMetal.bundle/Contents; N=$M/NativeAdrenoMetal.bundle/Contents
python3 addon-replace.py $W/addon/addon-stay.bin $W/addon/addon-surfaces.bin $B/Info.plist $N/Info.plist $B/MacOS/NativeAdrenoMetal $N/MacOS/NativeAdrenoMetal $B/_CodeSignature/CodeResources $N/_CodeSignature/CodeResources +Library/LaunchDaemons/org.unixnu.tb321fu.growdata.plist ws/device/package/LaunchDaemons/org.unixnu.tb321fu.growdata.plist
H=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["cdhash"])' $M/metal-bundle.json)
python3 ws/UniXNU/scripts/trust-append-module.py $W/trustcache/trustcache-sound.bin $W/trustcache/trustcache-surfaces.bin $H
. ./args.sh; export TRUST=$W/trustcache/trustcache-surfaces.bin
./stage.sh 7p "autoreset=900 $A7dpu" $W/seed/data.dbr $W/addon/addon-surfaces.bin 2>&1 | tail -4

#!/bin/zsh
# pack-metal.sh - put the driver that build-metal.sh made into the add-on (addon-stay -> addon-surfaces) and the trust cache, then stage 7p.
set -e -o pipefail; cd ~/unixnu-tb321fu; W=$PWD/ws/out; M=$PWD/ws/nmbuild/out/metal; B=GPUBundles/NativeAdrenoMetal.bundle/Contents; N=$M/NativeAdrenoMetal.bundle/Contents
python3 addon-replace.py $W/addon/addon-stay.bin $W/addon/addon-surfaces.bin $B/Info.plist $N/Info.plist $B/MacOS/NativeAdrenoMetal $N/MacOS/NativeAdrenoMetal $B/_CodeSignature/CodeResources $N/_CodeSignature/CodeResources +Library/LaunchDaemons/org.unixnu.tb321fu.growdata.plist ws/device/package/LaunchDaemons/org.unixnu.tb321fu.growdata.plist
# the video decoder's test program and, if there, the tablet's own video firmware (never share the image); the test clips are too large (par/video/NOTES.md)
V=$PWD/par/video; add=(bin/tb321fu-video-test=$V/build/test/tablet/tb321fu-video-test:755); F=$PWD/private-video/vpu33_4v.mbn; [ -f $F ] && add+=(EFI/UniXNU/firmware/Video/vpu33_4v.mbn=$F:644)
python3 addon-add.py $W/addon/addon-surfaces.bin $W/addon/addon-video.bin $add; mv $W/addon/addon-video.bin $W/addon/addon-surfaces.bin
VH=$(codesign -dvvv $V/build/test/tablet/tb321fu-video-test 2>&1 | sed -n 's/^CDHash=//p')
H=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["cdhash"])' $M/metal-bundle.json)
python3 ws/UniXNU/scripts/trust-append-module.py $W/trustcache/trustcache-sound.bin $W/trustcache/trustcache-surfaces.bin $H $VH
. ./args.sh; export TRUST=$W/trustcache/trustcache-surfaces.bin
./stage.sh 7p "autoreset=900 $A7dpu" $W/seed/data.dbr $W/addon/addon-surfaces.bin 2>&1 | tail -4

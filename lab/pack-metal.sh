#!/bin/zsh
# pack-metal.sh - put the driver that build-metal.sh made into the add-on (addon-stay -> addon-surfaces) and the trust cache, then stage 7p.
set -e -o pipefail; cd ~/unixnu-tb321fu; W=$PWD/ws/out; M=$PWD/ws/nmbuild/out/metal; B=GPUBundles/NativeAdrenoMetal.bundle/Contents; N=$M/NativeAdrenoMetal.bundle/Contents
# the sound plug-in, which since the microphones differs from the one in addon-stay
AUDIO=$W/hal; python3 ws/device/scripts/build-tb321fu-audio-hal.py $AUDIO; D=audio/Tb321fuAudio.driver/Contents; DN=$AUDIO/Tb321fuAudio.driver/Contents
python3 addon-replace.py $W/addon/addon-stay.bin $W/addon/addon-surfaces.bin $B/Info.plist $N/Info.plist $B/MacOS/NativeAdrenoMetal $N/MacOS/NativeAdrenoMetal $B/_CodeSignature/CodeResources $N/_CodeSignature/CodeResources $D/Info.plist $DN/Info.plist $D/MacOS/Tb321fuAudio $DN/MacOS/Tb321fuAudio $D/_CodeSignature/CodeResources $DN/_CodeSignature/CodeResources +Library/LaunchDaemons/org.unixnu.tb321fu.growdata.plist ws/device/package/LaunchDaemons/org.unixnu.tb321fu.growdata.plist
# the video decoder's test program and, if there, the tablet's own video firmware (never share the image); the test clips are too large (par/video/NOTES.md)
V=$PWD/par/video; add=(bin/tb321fu-video-test=$V/build/test/tablet/tb321fu-video-test:755); F=$PWD/private-video/vpu33_4v.mbn; [ -f $F ] && add+=(EFI/UniXNU/firmware/Video/vpu33_4v.mbn=$F:644)
# the front camera as a webcam, with the sensor's settings from the tablet (never share the image)
C=$PWD/webcam/out/tb321fu-webcam; add+=(bin/tb321fu-webcam=$C:755 bin/tb321fu-webcam.txt=$PWD/private-camera/sensors.txt:644 Library/LaunchDaemons/org.unixnu.tb321fu.webcam.plist=$PWD/ws/device/package/LaunchDaemons/org.unixnu.tb321fu.webcam.plist:644)
# the login window's part of Turn Screen (turn/login): the screen turns with the tablet before anybody logs in
L=$PWD/turn/login/out/tb321fu-loginturn; add+=(bin/tb321fu-loginturn=$L:755 Library/LaunchAgents/org.unixnu.tb321fu.loginturn.plist=$PWD/ws/device/package/LaunchAgents/org.unixnu.tb321fu.loginturn.plist:644)
add+=(bin/raytracing=$PWD/ws/device/apps/raytracing/raytracing:755)                      # which apps get ray tracing (NativeMetal 0025)
# the stand-in the kernel runs for the two daemons it refuses (deny-exec: mobileactivationd, cryptexd). It closes every connection at once; without it
# launchd keeps the requests and who asks waits for ever: powerd half an hour after each start, and with it pmset and everybody who asks powerd
S=$W/absent; python3 ws/UniXNU/scripts/absent-service/build.py $S macos27; add+=(bin/unixnu-absentd=$S/bin/unixnu-absentd:755)
python3 addon-add.py $W/addon/addon-surfaces.bin $W/addon/addon-video.bin $add; mv $W/addon/addon-video.bin $W/addon/addon-surfaces.bin
VH=$(codesign -dvvv $V/build/test/tablet/tb321fu-video-test 2>&1 | sed -n 's/^CDHash=//p')
AH=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["cdhash"])' $AUDIO/trust.json)
CH=$(codesign -dvvv $C 2>&1 | sed -n 's/^CDHash=//p')
LH=$(codesign -dvvv $L 2>&1 | sed -n 's/^CDHash=//p')
SH=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["cdhash"])' $S/report.json)
H=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["cdhash"])' $M/metal-bundle.json)
python3 ws/UniXNU/scripts/trust-append-module.py $W/trustcache/trustcache-sound.bin $W/trustcache/trustcache-surfaces.bin $H $VH $CH $LH $AH $SH
. ./args.sh; [ -n "$MORE" ] && A7dpu=${A7dpu/initproc-trace=1 /} && A7dpu=${A7dpu/crash-trace=1 /}; export TRUST=$W/trustcache/trustcache-surfaces.bin
./stage.sh 7p "autoreset=900 $A7dpu${MORE:+ $MORE}" $W/seed/data.dbr $W/addon/addon-surfaces.bin 2>&1 | tail -4

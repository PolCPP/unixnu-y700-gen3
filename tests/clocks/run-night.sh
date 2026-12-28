#!/bin/sh
# The clock drivers as they lie in ws/device, with what a sleep turns down (Tb321fuNight.cpp's hardware half). A few seconds.
cd "$(dirname "$0")" || exit 1
DEV=../../../ws/device/package; mkdir -p out/w
cp $DEV/power/Tb321fuMemory.cpp $DEV/power/Tb321fuCpuFreq.cpp $DEV/power/Tb321fu*.h out/w/
F="-std=c++20 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -fsanitize=address,undefined -fno-sanitize-recover=undefined"
sed 's|"../CpuSpeed.h"|"CpuSpeed.h"|' out/w/Tb321fuClocks.h > out/w/x && mv out/w/x out/w/Tb321fuClocks.h
cc -O1 -g -c $DEV/audio/QcomRpmh.c -o out/rpmh.host && \
c++ $F -DNIGHT -include algorithm -DTB_CLOCKS_FAKE -I fake -I out/w -I $DEV -I $DEV/audio drivers.cpp out/w/Tb321fuMemory.cpp out/w/Tb321fuCpuFreq.cpp -x none out/rpmh.host -o out/night || exit 1
bad=0; for s in night nightnot nightnogpu off read nobus busy silent lost follow quick units; do out/night $s & p="$p $!"; done
for i in $p; do wait $i || bad=1; done
rm -rf out/*.dSYM out/w; [ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad

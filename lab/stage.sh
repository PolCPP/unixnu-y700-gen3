#!/bin/zsh
# stage.sh STAGE "kernel args" [seed] [addon]  - assemble and check one stage image. Sends nothing to the tablet.
set -e
B=$HOME/unixnu-tb321fu; W=$B/ws; O=macos-27.3-26C5035r; K=$W/UniXNU/out/tb321fu/$O/tb321fu_macos; S=$1; T=$W/out/${OUT:-stage-$S}; SEED=${3:-$W/out/seed/empty.dbr}; ADDON=$4
. $B/env.sh; cd $W/UniXNU; mkdir -p $T; a=(); for x in ${=2}; do a+=(--kernel-arg $x); done
case $S in 4-smp|7o*|7p*) sed -i '' 's#device:dts/tb321fu-one-core.dts#device:dts/tb321fu.dts#' $W/device/board.toml; trap 'sed -i "" "s#device:dts/tb321fu.dts#device:dts/tb321fu-one-core.dts#" $W/device/board.toml' EXIT;; esac
TC=${TRUST:-$W/out/trust/trustcache.bin}; x=(); c=(); [ -n "$ADDON" ] && { x=(--gpu-addon $ADDON); c=(--gpu-addon $ADDON); }
case $S in 6*|7*) c+=(--root-policies $K/tree/build/tb321fu-source-storage/root-policies.bin --storage-report $W/out/kernel/source-storage.json);; esac
python3 $W/device/scripts/prepare-tb321fu-kernel.py $W/out/kernel/kernel.macho $T/kernel-probe.lzma --unixnu $W/UniXNU --uefi $B/uefi-sheng $a > $T/prepare.log
UNIXNU_UNIQUE_CHIP_ID=$(cat $B/keys/unique-chip-id) ./unixnu build payload -D ../device --os $O --kernel $T/kernel-probe.lzma --trust-cache $TC --data-ramdisk $SEED $x $a > $T/payload.log 2>&1 || { tail -5 $T/payload.log; exit 1; }
cp $K/payload/payload.img $T/payload.img
python3 $W/device/scripts/check-tb321fu-payload.py $T/payload.img --stage $S --unique-chip-id-file $B/keys/unique-chip-id --prepared $T/kernel-probe.lzma.json --kernel $T/kernel-probe.lzma --trust-cache $TC --data-ramdisk $SEED $c > $T/check-payload.log 2>&1 & p1=$!
python3 $W/device/scripts/check-tb321fu-adt.py --payload $T/payload.img --live-dts $B/tablet/live.dts > $T/check-adt.log 2>&1 & p2=$!
r=0; wait $p1 || { r=1; echo "PAYLOAD CHECK"; tail -8 $T/check-payload.log; }; wait $p2 || { r=1; echo "ADT CHECK"; tail -8 $T/check-adt.log; }; [ $r = 0 ]
python3 $W/device/scripts/build-tb321fu-bootimg.py --unixnu . --uefi $B/uefi-sheng --firmware $B/out/${FW:-firmware-ten} --ramdisk $T/payload.img --avb-key $B/avb/test/data/testkey_rsa4096.pem --out $T/boot.img > $T/bootimg.log
grep 'kernel args' $T/payload.log; avbtool verify_image --image $T/boot.img --key $B/avb/test/data/testkey_rsa4096.pem | grep -c Successfully; shasum -a 256 $T/boot.img | cut -c1-64 > $T/boot.sha256; echo "stage $S READY"

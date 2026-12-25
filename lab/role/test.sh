#!/bin/zsh
# test.sh - role.py against a real APFS image: macOS sets a role, role.py takes it away, fsck and macOS agree. Then the other way.
set -e; H=${0:A:h}; T=$(mktemp -d); trap 'hdiutil detach -quiet $D 2>/dev/null; rm -rf $T' EXIT; cd $T
truncate -s 300m i.img; up() { hdiutil attach -nobrowse -nomount -noverify -imagekey diskimage-class=CRawDiskImage i.img > o 2>/dev/null; D=$(head -1 o | awk '{print $1}'); C=$(diskutil list -plist $D >/dev/null; diskutil info -plist $D | plutil -extract APFSContainerReference raw - 2>/dev/null || true); }
up; newfs_apfs -v Data $D > /dev/null; hdiutil detach -quiet $D; up; V=$(awk '/s1/{print $1}' o | tail -1); echo "volume $V"; U=$(diskutil info -plist $V | plutil -extract VolumeUUID raw -)
M=$T/m; mkdir $M; diskutil mount nobrowse -mountPoint $M $V > /dev/null; for i in {1..300}; do echo $i > $M/f$i; done
diskutil apfs changeVolumeRole $V D | tail -1; echo more > $M/after; r() { diskutil apfs list | grep -E "^[ |]*APFS Volume Disk \(Role\): *${V#/dev/} " || echo 'no such volume'; }; r
diskutil unmount $V > /dev/null; hdiutil detach -quiet $D
python3 -I $H/role.py show i.img; python3 -I $H/role.py set i.img $U 0; up; V=$(awk '/s1/{print $1}' o | tail -1); fsck_apfs -n $V | tail -2; diskutil mount nobrowse -mountPoint $M $V >/dev/null; ls $M | wc -l; r; echo x > $M/again; diskutil unmount $V >/dev/null; hdiutil detach -quiet $D
python3 -I $H/role.py set i.img $U 64; up; V=$(awk '/s1/{print $1}' o | tail -1); fsck_apfs -n $V | tail -1; r; echo TEST DONE

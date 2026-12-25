#!/bin/zsh
# install-menu.sh check|install|undo - put the start menu (macOS / Android) into the active boot partition, or the original back.
# The tablet must show its fastboot screen. "install" goes on only if both systems were tried from memory with this very image (TRIED below),
# the partition still holds the original or the menu this script wrote last (its sum: FLASHED; a copy is pulled to KEEP first), and the copies on this Mac are sound. Touches boot_a only; never the bootloader lock or the other slot.
set -e; cd ~/unixnu-tb321fu; P=~/Library/Android/sdk/platform-tools; S=${TB321FU_SERIAL:?the serial number fastboot shows}; N=ws/out/stage-dual/boot.img; O=tablet/boot_a; TRIED=ws/out/stage-dual/tried.sha256; FLASHED=ws/out/flashed-menu.sha256; KEEP=ws/out/flashed-menu.img
die() { echo "STOP: $*"; exit 1; }; sum() { shasum -a 256 $1 | cut -c1-64; }; var() { $P/fastboot -s $S getvar $1 2>&1 | sed -n "s/^$1: *//p" | head -1; }
infb() { for i in {1..90}; do $P/fastboot devices | grep -q $S && return 0; sleep 1; done; die "no fastboot screen"; }
[ "$(stat -f %z $N)" = 100663296 ] && [ "$(stat -f %z $O)" = 100663296 ] || die "an image has the wrong size"
[ "$(sum $N)" = "$(cat ws/out/stage-dual/boot.sha256)" ] || die "the menu image changed since it was packed"
B=~/Backups/tb321fu-2026-12-23; C=$(find $B -name 'boot_a*' | head -1); [ -n "$C" ] && { case $C in *.gz) h=$(gunzip -c $C | shasum -a 256 | cut -c1-64);; *) h=$(sum $C);; esac; [ "$h" = "$(sum $O)" ] || die "the two copies of the original differ"; echo "original: two equal copies"; } || echo "original: one copy only"
[ "$1" = offline ] && { echo "offline checks passed"; exit; }
infb; [ "$(var product)" = kirby ] || die "wrong tablet"; [ "$(var unlocked)" = yes ] || die "bootloader not unlocked"; [ "$(var current-slot)" = a ] || die "slot is not a"
for v in slot-successful:a slot-unbootable:a slot-retry-count:a battery-voltage; do echo "$v $(var $v)"; done
back() { $P/fastboot -s $S flash boot_a ${1:-$O} && $P/fastboot -s $S set_active a; }
case $1 in
undo) back; echo "original start-up is back";;
check|install)
  $P/fastboot -s $S reboot recovery; for i in {1..120}; do [ "$($P/adb -s $S get-state 2>/dev/null)" = recovery ] && break; sleep 1; done; sleep 5
  sleep 12; wait4() { for i in {1..60}; do [ "$($P/adb -s $S get-state 2>/dev/null)" = recovery ] && return 0; sleep 1; done; die "TWRP does not answer, nothing written"; }; wait4  # its cable drops once, some seconds after the start
  h=$($P/adb -s $S shell 'sha256sum /dev/block/by-name/boot_a' | cut -c1-64); echo "boot_a on the tablet: ${h:-unreadable}"
  R=; if [ "$h" = "$(sum $O)" ]; then R=$O; elif [ -f $FLASHED ] && [ "$h" = "$(cat $FLASHED)" ]; then
    [ -f $KEEP ] && [ "$(sum $KEEP)" = "$h" ] || $P/adb -s $S exec-out 'cat /dev/block/by-name/boot_a' > $KEEP; [ "$(sum $KEEP)" = "$h" ] && R=$KEEP; fi
  wait4; n=$($P/adb -s $S exec-out 'dd if=/dev/block/by-name/misc bs=32 count=1 2>/dev/null' | tr -d '\0' | tr -cd 'a-z-')
  [ -z "$n" ] || echo "note: the bootloader still holds '$n', so the next plain start goes there once; choose Reboot > System in it"
  wait4; $P/adb -s $S reboot bootloader; sleep 5; infb
  [ -n "$R" ] || die "boot_a holds neither the original nor our last menu"; echo "way back: $R"
  [ $1 = check ] && { echo "check passed, nothing written"; exit; }
  [ -f $TRIED ] && [ "$(cat $TRIED)" = "$(sum $N)" ] || die "write the image's sum into $TRIED once both systems started from it"
  $P/fastboot -s $S flash boot_a $N || { back $R; die "writing failed, $R written back"; }; sum $N > $FLASHED
  for v in slot-successful:a slot-unbootable:a slot-retry-count:a; do echo "$v $(var $v)"; done
  echo "MENU INSTALLED: now start Android once (it marks the slot good), then macOS";;
*) die "say check, install or undo";; esac

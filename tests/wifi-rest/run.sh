#!/bin/sh
# Does the Wi-Fi worker rest when nothing is to do? The real nw_awdl_bridge.c on a computer, with a pretended clock. A few seconds.
#   tests/wifi-rest/run.sh [FILE...]     FILE: other versions of the bridge, to see where those fail; -v before them: the driver's own lines too
# It needs the driver's fetched sources (drivers/Ath12kWifi/out: ath12k-src and pinned), which building the driver once leaves there.
# WIFI=FOLDER takes them from another copy of drivers/Ath12kWifi.
HERE=$(cd "$(dirname "$0")" && pwd) || exit 2
OWN=$HERE/../../drivers/Ath12kWifi; WIFI=${WIFI:-$OWN}; RES=$(clang -print-resource-dir)/include
[ -d "$WIFI/out/ath12k-src" ] && [ -d "$WIFI/out/pinned" ] || { echo "no fetched sources in $WIFI/out: build the driver first, or say WIFI=FOLDER"; exit 2; }
V=; [ "$1" = -v ] && { V=-v; shift; }
[ $# -gt 0 ] || set -- "$OWN/src/nw_awdl_bridge.c"
OUT=$(mktemp -d /tmp/wifi-rest.XXXXXX) || exit 2; trap 'rm -rf "$OUT"' EXIT
I="-I shim/include -I include -I src -I out/pinned -I out -I out/ath12k-src"; rc=0
for f in "$@"; do
  case $f in /*) ;; *) f=$PWD/$f;; esac
  echo "== $f"
  ( cd "$WIFI" && for s in "$HERE/test.c" src/nw_awdl_proto.c src/nw_p2p_awdl.c; do
      clang -c -O1 -g -ffreestanding -fno-builtin -std=gnu11 -w -nostdinc -isystem shim/libc -isystem "$RES" -include lx_pci.h $I "-DBRIDGE=\"$f\"" "$s" -o "$OUT/$(basename "$s" .c).o" || exit 1
    done ) || exit 2
  clang "$OUT"/*.o -o "$OUT/test" || exit 2
  "$OUT/test" $V || rc=1
done
exit $rc

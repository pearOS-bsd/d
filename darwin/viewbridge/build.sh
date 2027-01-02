#!/bin/sh
# ViewBridgeAuxiliary.xpc:  sh build.sh OUTDIR   (CC, LD64 as common/build-objc.sh)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"
B="$O/ViewBridgeAuxiliary.xpc/Contents"
mkdir -p "$B/MacOS"
cp "$H/Info.plist" "$B/Info.plist"
export MINOS=26.7 SDKVER=26.7.2
sh "$H/../common/build-objc.sh" "$B/MacOS/ViewBridgeAuxiliary" "$H/ViewBridgeAuxiliary.c"

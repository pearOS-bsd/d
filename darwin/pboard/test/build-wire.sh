#!/bin/sh
# sh build-wire.sh OUT -> OUT/pbwire (Mach-O x86_64: runs on pearOS with the Mac's CoreFoundation for "apple")
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
sh "$H/../../common/build-objc.sh" "$O/pbwire" "$H/pbwire.c" "$H/../pbcore.c"

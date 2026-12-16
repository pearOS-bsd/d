#!/bin/sh
# sh test/build.sh OUT -> OUT/unwire (Mach-O x86_64; run on pearOS with the Mac's Foundation + UserNotifications.framework)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
sh "$H/../../common/build-objc.sh" "$O/unwire" "$H/unwire.m" "$H/../unservice.m"

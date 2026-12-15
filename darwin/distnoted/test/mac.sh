#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Differential test on a Mac: the same client (dntest) against Apple's distnoted (the user's agent, com.apple.distributed_notifications@Uv3) and against ours
# (a job of the user's launchd domain that serves another name); the lines of output except TIME: must be identical.  Needs clang; no root, nothing is installed.
#   sh test/mac.sh [OUTDIR]
set -e
H=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$(mktemp -d)}; mkdir -p $O; cd $O
CC=${CC:-clang}
$CC -fblocks -O1 -Wall -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o dntest $H/test/dntest.c
$CC -fblocks -O1 -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o distnoted $H/distnoted.c
file distnoted | head -1
U=$(id -u); NAME=com.pearos.t.dn
cat > $O/$NAME.plist <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$O/distnoted</string><string>-v</string><string>agent=$NAME@Uv3</string><string>super=$NAME@0v3</string></array>
<key>MachServices</key><dict><key>$NAME@Uv3</key><true/></dict>
<key>StandardErrorPath</key><string>$O/ours.log</string>
</dict></plist>
PL
launchctl bootstrap gui/$U $O/$NAME.plist
trap 'launchctl bootout gui/$U/$NAME 2>/dev/null' EXIT
echo "== against Apple's distnoted"; ./dntest com.apple.distributed_notifications@Uv3 > apple.out 2>&1 || { cat apple.out; echo "apple status $?"; }
cat apple.out
echo "== against ours"; ./dntest $NAME@Uv3 > ours.out 2>&1 || { cat ours.out; echo "ours status $?"; }
cat ours.out; echo "-- ours.log"; cat ours.log 2>/dev/null | head -20
grep -v '^TIME:' apple.out > apple.cmp; grep -v '^TIME:' ours.out > ours.cmp
diff apple.cmp ours.cmp && echo "IDENTICAL (except TIME:)"

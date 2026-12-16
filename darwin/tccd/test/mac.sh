#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Differential test on a Mac: the same client (tcctest, libxpc only) against Apple's com.apple.tccd.system and against ours (a system job that serves another name).
# Needs clang and sudo; installs nothing and removes its job at the end.  A difference is a finding, not a failure: the output is printed and compared (the
# machine decides some answers: the rows of its TCC.db, the code signature of the client); exit 0 when ours answers as research/docs/TCC-WIRE.md says.
#   sh test/mac.sh [OUTDIR]
set -e
H=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$(mktemp -d)}; mkdir -p $O; cd $O
CC=${CC:-clang}
$CC -fblocks -O1 -Wall -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o tcctest $H/test/tcctest.c
$CC -fblocks -O1 -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o tccd $H/tccd.c -Wl,-weak-lsqlite3
NAME=com.pearos.t.tccd; SVC=$NAME.system
cat > $O/$NAME.plist <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$O/tccd</string><string>system=$SVC</string></array>
<key>MachServices</key><dict><key>$SVC</key><true/></dict>
<key>StandardErrorPath</key><string>$O/ours.log</string>
</dict></plist>
PL
sudo chown root:wheel $O/$NAME.plist; sudo chmod 644 $O/$NAME.plist
sudo launchctl bootstrap system $O/$NAME.plist
trap 'sudo launchctl bootout system/$NAME 2>/dev/null' EXIT
echo "== against Apple's tccd (system instance)"; sudo ./tcctest com.apple.tccd.system > apple.out 2>&1 || echo "apple status $?"; sudo ./tcctest com.apple.tccd.system v > apple.desc 2>&1 || true
cat apple.out
echo "== against ours"; sudo ./tcctest $SVC > ours.out 2>&1 || echo "ours status $?"; sudo ./tcctest $SVC v > ours.desc 2>&1 || true
cat ours.out; echo "-- ours.log"; head -30 ours.log 2>/dev/null
if diff apple.out ours.out; then echo "IDENTICAL"; else echo "DIFFERENT (see above)"; fi
# the shapes that do not depend on the machine
grep -q "^preflight bogus service: keys=.* auth_error_code=2u auth_error_string=Invalid Service Name: kTCCServiceBogus" ours.out
grep -q "^unknown function: keys=0 " ours.out
grep -q "^no function key: keys=0 " ours.out

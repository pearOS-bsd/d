#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Differential test on a Mac: the same client (rbtest) against Apple's runningboardd and against ours (a system job that serves another name).
# Needs clang and sudo; installs nothing and removes its job at the end.  Apple's side refuses what a client without its entitlements asks for, so a
# difference here is a finding, not a failure: the output is printed and compared; exit 0 when ours answers as expected.
#   sh test/mac.sh [OUTDIR]
set -e
H=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$(mktemp -d)}; mkdir -p $O; cd $O
CC=${CC:-clang}
$CC -fblocks -O1 -Wall -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o rbtest $H/test/rbtest.c
$CC -fblocks -O1 -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o runningboardd $H/runningboardd.c
NAME=com.pearos.t.rb; SVC=$NAME.service
cat > $O/$NAME.plist <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$O/runningboardd</string><string>$SVC</string></array>
<key>MachServices</key><dict><key>$SVC</key><true/></dict>
<key>StandardErrorPath</key><string>$O/ours.log</string>
</dict></plist>
PL
sudo chown root:wheel $O/$NAME.plist; sudo chmod 644 $O/$NAME.plist
sudo launchctl bootstrap system $O/$NAME.plist
trap 'sudo launchctl bootout system/$NAME 2>/dev/null' EXIT
echo "== against Apple's runningboardd"; ./rbtest > apple.out 2>&1 || echo "apple status $?"; ./rbtest com.apple.runningboard v > apple.desc 2>&1 || true
cat apple.out; echo "-- Apple, with descriptions"; cat apple.desc
for f in *.bpl; do echo "-- Apple archive $f"; plutil -p $f; done
mkdir -p apple-arch; mv *.bpl apple-arch/
echo "== against ours"; ./rbtest $SVC > ours.out 2>&1 || echo "ours status $?"; ./rbtest $SVC v > ours.desc 2>&1 || true
cat ours.out; echo "-- ours, with descriptions"; cat ours.desc; for f in *.bpl; do echo "-- our archive $f"; plutil -p $f; done; echo "-- ours.log"; cat ours.log 2>/dev/null | head -20
if diff apple.out ours.out; then echo "IDENTICAL"; else echo "DIFFERENT (see above)"; fi
grep -q "^handshakeWithRequest:: reply dictionary response=RBSHandshakeResponse" ours.out

#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Differential test on a Mac: the same client (odtest) against Apple's opendirectoryd and against ours (a system job that serves other names);
# the lines of output except TIME: must be identical.  Needs clang and sudo; installs nothing and removes its job at the end.
#   sh test/mac.sh [OUTDIR]
set -e
H=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$(mktemp -d)}; mkdir -p $O; cd $O
CC=${CC:-clang}
$CC -fblocks -O1 -Wall -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o odtest $H/test/odtest.c
$CC -fblocks -O1 -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o opendirectoryd $H/opendirectoryd.c
NAME=com.pearos.t.od; SVC=$NAME.libinfo
# the accounts of the Mac for the names the test asks about: root and wheel only, as in every Mac
printf 'root:*:0:0:System Administrator:/var/root:/bin/sh\n' > passwd; printf 'wheel:*:0:root\n' > group
cat > $O/$NAME.plist <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$O/opendirectoryd</string><string>-v</string><string>libinfo=$SVC</string><string>membership=$NAME.membership</string><string>passwd=$O/passwd</string><string>group=$O/group</string></array>
<key>MachServices</key><dict><key>$SVC</key><true/><key>$NAME.membership</key><true/></dict>
<key>StandardErrorPath</key><string>$O/ours.log</string>
</dict></plist>
PL
sudo chown root:wheel $O/$NAME.plist; sudo chmod 644 $O/$NAME.plist
sudo launchctl bootstrap system $O/$NAME.plist
trap 'sudo launchctl bootout system/$NAME 2>/dev/null' EXIT
echo "== against Apple's opendirectoryd"; ./odtest > apple.out 2>&1 || { cat apple.out; echo "apple status $?"; }
cat apple.out
echo "== against ours"; ./odtest $SVC > ours.out 2>&1 || { cat ours.out; echo "ours status $?"; }
cat ours.out; echo "-- ours.log"; cat ours.log 2>/dev/null | head -20
grep -v '^TIME:' apple.out > apple.cmp; grep -v '^TIME:' ours.out > ours.cmp
diff apple.cmp ours.cmp && echo "IDENTICAL (except TIME:)"

#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Differential test on a Mac: the same client (odtest) against Apple's opendirectoryd and against ours (a system job that serves other names);
# the lines of output except TIME: must be identical.  Needs clang and sudo; installs nothing and removes its job at the end.
#   sh test/mac.sh [OUTDIR]
set -e
H=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$(mktemp -d)}; mkdir -p $O; cd $O
CC=${CC:-clang}
$CC -fblocks -O1 -Wall -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o odtest $H/test/odtest.c
for f in crypt-sha256 crypt-sha512 misc; do $CC -O2 -w -ffreestanding -fno-builtin -nostdlibinc -I$H/crypt-compat -c $H/upstream/freebsd-libcrypt/$f.c -o $f.o; done
$CC -fblocks -O1 -Wno-incompatible-library-redeclaration -Wno-builtin-requires-header -o opendirectoryd $H/opendirectoryd.c crypt-sha256.o crypt-sha512.o misc.o
$CC -O1 -Wall -o odapi $H/test/odapi.c -framework OpenDirectory -framework CoreFoundation
$CC -O1 -Wall -dynamiclib -o odrename.dylib $H/test/odrename.c
NAME=com.pearos.t.od; SVC=$NAME.libinfo
# the accounts of the Mac for the names the test asks about: root and wheel only, as in every Mac
# (Apple's side runs as root: it hides AuthenticationAuthority of another user's record)
# a user with a password for the API service: made on the Mac, the same one in our files (the hash is `openssl passwd -6 -salt aupwsalt au-Pw-1`, what FreeBSD writes)
AU=auodtest; PW=au-Pw-1; HASH='$6$aupwsalt$KikiHHL1TnHfAtAvAIJHQMc36tY71nyesEfqdv9WPsP09E13x7surzyjIWXkga5KM/AtFPL736Zy0EpjtsM04.'
sudo dscl . -create /Users/$AU
for kv in "UniqueID 701" "PrimaryGroupID 20" "UserShell /bin/sh" "NFSHomeDirectory /Users/$AU"; do sudo dscl . -create /Users/$AU $kv; done
sudo dscl . -passwd /Users/$AU $PW
RSH=$(dscl . -read /Users/root UserShell | awk '{print $2}')	# /bin/sh on a Mac, /bin/bash on CI's runners
printf 'root:*:0:0:System Administrator:/var/root:%s\n%s:*:701:20::/Users/%s:/bin/sh\n' $RSH $AU $AU > passwd
printf 'root:*:0:0::0:0:System Administrator:/var/root:/bin/sh\n%s:%s:701:20::0:0::/Users/%s:/bin/sh\n' $AU "$HASH" $AU > master.passwd; printf 'wheel:*:0:root\n' > group
cat > $O/$NAME.plist <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$O/opendirectoryd</string><string>-v</string><string>libinfo=$SVC</string><string>membership=$NAME.membership</string><string>api=$NAME.api</string><string>passwd=$O/passwd</string><string>master=$O/master.passwd</string><string>group=$O/group</string></array>
<key>MachServices</key><dict><key>$SVC</key><true/><key>$NAME.membership</key><true/><key>$NAME.api</key><true/></dict>
<key>StandardErrorPath</key><string>$O/ours.log</string>
</dict></plist>
PL
sudo chown root:wheel $O/$NAME.plist; sudo chmod 644 $O/$NAME.plist
sudo launchctl bootstrap system $O/$NAME.plist
trap 'sudo launchctl bootout system/$NAME 2>/dev/null; sudo dscl . -delete /Users/$AU' EXIT
echo "== against Apple's opendirectoryd"; ./odtest > apple.out 2>&1 || { cat apple.out; echo "apple status $?"; }
cat apple.out
echo "== against ours"; ./odtest $SVC > ours.out 2>&1 || { cat ours.out; echo "ours status $?"; }
cat ours.out; echo "-- ours.log"; cat ours.log 2>/dev/null | head -20
echo "== API service: Apple's, then ours"
for u in "$AU $PW" "root x" "au-no-such-user x"; do echo "-- $u"; sudo ./odapi $u; done > apple-api.out 2>&1 || true
for u in "$AU $PW" "root x" "au-no-such-user x"; do echo "-- $u"; DYLD_INSERT_LIBRARIES=$O/odrename.dylib OD_API=$NAME.api ./odapi $u; done > ours-api.out 2>&1 || true
cat apple-api.out; echo "-- ours"; cat ours-api.out
grep -q 'the password: 1 error 0' ours-api.out
diff apple-api.out ours-api.out && echo "IDENTICAL API"
grep -v '^TIME:' apple.out > apple.cmp; grep -v '^TIME:' ours.out > ours.cmp
diff apple.cmp ours.cmp && echo "IDENTICAL (except TIME:)"

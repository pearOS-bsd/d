#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# On a Mac: Apple's libsystem_containermanager against Apple's containermanagerd and against ours (a launchd job under another name); the lines must be equal.
#     sh darwin/containermanagerd/test/mac.sh OUT
H="$(cd "$(dirname "$0")/.." && pwd)"; mkdir -p "$1"; O="$(cd "$1" && pwd)"
CC="${CC:-clang}"; A="-arch x86_64 -w -fblocks"; NAME=org.pearos.test.containermanagerd
$CC $A -o "$O/cmd" "$H/containermanagerd.c" "$H/../common/mcm.c" "$H/../common/csent.c" || exit 1
$CC $A -dynamiclib -o "$O/interpose.dylib" "$H/test/interpose.c" || exit 1
$CC $A -o "$O/client" "$H/test/client.c" || exit 1
cat > "$O/entitlements.plist" <<E
<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>com.apple.security.application-groups</key><array><string>group.org.pearos.cmtest</string></array></dict></plist>
E
codesign -s - -f "$O/cmd" "$O/interpose.dylib" || exit 1
codesign -s - -f -i org.pearos.cmtest-client --entitlements "$O/entitlements.plist" "$O/client" || exit 1
cat > "$O/job.plist" <<E
<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$O/cmd</string><string>name=$NAME</string></array>
<key>MachServices</key><dict><key>$NAME</key><true/></dict><key>StandardErrorPath</key><string>$O/daemon.log</string></dict></plist>
E
D=gui/$(id -u); launchctl print "$D" >/dev/null 2>&1 || D=user/$(id -u)
launchctl bootout "$D/$NAME" 2>/dev/null
launchctl bootstrap "$D" "$O/job.plist" || exit 1
# Apple first: it makes the containers, both then answer for existing ones
"$O/client" > /dev/null
"$O/client" > "$O/apple.txt"; a=$?
DYLD_INSERT_LIBRARIES="$O/interpose.dylib" "$O/client" > "$O/ours.txt"; o=$?
launchctl bootout "$D/$NAME"
cat "$O/daemon.log"
if cmp -s "$O/apple.txt" "$O/ours.txt" && [ $a = 0 ] && [ $o = 0 ]; then echo "the same $(wc -l < "$O/apple.txt" | tr -d ' ') lines"; exit 0; fi
echo "DIFFERENT (status $a / $o)"; diff "$O/apple.txt" "$O/ours.txt"; exit 1

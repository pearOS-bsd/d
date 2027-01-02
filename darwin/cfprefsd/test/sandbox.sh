#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# macOS only (needs sudo without a password, or SUDO="sudo -S ..." for a lab machine): one sandboxed program (sandbox.c) against
# Apple's cfprefsd and against ours in Apple's test mode; what it prints and which files appear must be equal.
#   sh darwin/cfprefsd/test/sandbox.sh WORKDIR
set -e
H="$(cd "$(dirname "$0")" && pwd)"; W="$(mkdir -p "$1" && cd "$1" && pwd)"; SUDO="${SUDO:-sudo -n}"; U=$(id -u); ID=$$
CC=clang MAC=1 sh "$H/../build.sh" "$W/out"
job() {	# label role program
	cat <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>Label</key><string>$1</string>
<key>ProgramArguments</key><array><string>$3</string><string>$2</string></array>
<key>EnvironmentVariables</key><dict><key>__CFPreferencesTestDaemon</key><string>1</string></dict>
<key>MachServices</key><dict><key>com.apple.cfprefsd.$2.test</key><true/></dict>
<key>StandardErrorPath</key><string>/tmp/$1.log</string>
</dict></plist>
EOF
}
cleanup() {
	launchctl bootout gui/$U/com.pearos.test.cfpagent 2>/dev/null || true
	$SUDO launchctl bootout system/com.pearos.test.cfpdaemon 2>/dev/null || true
}
trap cleanup EXIT
cleanup
job com.pearos.test.cfpagent agent "$W/out/cfprefsd" > "$W/agent.plist"
$SUDO cp "$W/out/cfprefsd" /tmp/pearos-test-cfprefsd
job com.pearos.test.cfpdaemon daemon /tmp/pearos-test-cfprefsd > "$W/daemon.plist"
$SUDO cp "$W/daemon.plist" /tmp/com.pearos.test.cfpdaemon.plist
$SUDO chown root:wheel /tmp/com.pearos.test.cfpdaemon.plist
launchctl bootstrap gui/$U "$W/agent.plist"
$SUDO launchctl bootstrap system /tmp/com.pearos.test.cfpdaemon.plist

run() {	# ours|apple
	n=$1$ID; A="$W/$n.app"
	mkdir -p "$A/Contents/MacOS"
	cat > "$A/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>com.pear.test.$n</string>
<key>CFBundleExecutable</key><string>t</string>
<key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
EOF
	cat > "$W/$n.ents" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>com.apple.security.app-sandbox</key><true/>
<key>com.apple.security.application-groups</key><array><string>PEAR0TEST0.$n</string></array>
<key>com.apple.security.temporary-exception.mach-lookup.global-name</key><array><string>com.apple.cfprefsd.agent.test</string><string>com.apple.cfprefsd.daemon.test</string></array>
<key>com.apple.security.temporary-exception.sbpl</key><array><string>(allow ipc-posix-shm-read-data (ipc-posix-name-prefix "test.cfprefs"))</string></array>
</dict></plist>
EOF
	sed -e "s/@ID@/$n/g" "$H/sandbox.c" > "$W/$n.c"
	clang "$W/$n.c" -o "$A/Contents/MacOS/t" -framework CoreFoundation
	codesign -f -s - --entitlements "$W/$n.ents" "$A"
	defaults write com.pear.test.other.$n seed realhome
	if [ $1 = ours ]; then env __CFPreferencesTestDaemon=1 "$A/Contents/MacOS/t" > "$W/$n.out"; else "$A/Contents/MacOS/t" > "$W/$n.out"; fi
	sleep 12
	{
		sed -e "s/0x[0-9a-f]*//g" -e "s/$n/ID/g" -e "s/  */ /g" "$W/$n.out"
		(cd "$HOME/Library" && find Containers/com.pear.test.$n/Data/Library/Preferences "Group Containers/PEAR0TEST0.$n" Preferences -name "*$n*.plist" | sed "s/$n/ID/g" | LC_ALL=C sort)
		echo "real foreign domain:"; defaults read com.pear.test.other.$n
	} > "$W/$1.txt"
	defaults delete com.pear.test.other.$n
}
run ours
run apple
diff "$W/apple.txt" "$W/ours.txt"
cat "$W/ours.txt"

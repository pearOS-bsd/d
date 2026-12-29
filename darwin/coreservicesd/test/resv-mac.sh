#!/bin/sh
# test/resv-mac.sh [OUTDIR], on a Mac: csd-resv (Apple's CarbonCore, FSReservation) against the Mac's coreservicesd and against ours as a launchd job of the
# user's session (CarbonCore takes the service name from CORESERVICESD_SERVICE_NAME); the two outputs must be equal.
set -e
H="$(cd "$(dirname "$0")/.." && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"; O=$(cd "$O" && pwd)
NAME=com.pearos.test.coreservicesd
clang -arch x86_64 -O1 -ffreestanding -fno-builtin -fno-stack-protector "$H/coreservicesd.c" -o "$O/coreservicesd" \
	-framework CoreFoundation -framework CoreServices -framework IOKit -framework DiskArbitration -licucore
clang -arch x86_64 -O1 -ffreestanding -fno-builtin -fno-stack-protector "$H/csd-resv.c" -o "$O/csd-resv" -framework CoreFoundation -framework CoreServices
cat > "$O/$NAME.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>Label</key><string>$NAME</string>
<key>ProgramArguments</key><array><string>$O/coreservicesd</string><string>$NAME</string></array>
<key>MachServices</key><dict><key>$NAME</key><true/></dict>
<key>EnvironmentVariables</key><dict><key>CSD_LOG</key><string>1</string></dict>
<key>StandardErrorPath</key><string>$O/coreservicesd.log</string>
</dict></plist>
PLIST
D="gui/$(id -u)"; launchctl print "$D" >/dev/null 2>&1 || D="user/$(id -u)"
"$O/csd-resv" > "$O/apple.txt"
launchctl bootstrap "$D" "$O/$NAME.plist"
trap 'launchctl bootout "$D/$NAME" 2>/dev/null || true' EXIT
CORESERVICESD_SERVICE_NAME=$NAME "$O/csd-resv" > "$O/ours.txt"
echo "== Apple's coreservicesd"; cat "$O/apple.txt"
# our daemon must really have served the run
echo "== ours"; cat "$O/ours.txt"; echo "== our log"; cat "$O/coreservicesd.log" 2>/dev/null || echo "(none)"; launchctl print "$D/$NAME" | grep -E "state|last exit|runs" || true
grep -q 'csd: cacheable factory 00000006' "$O/coreservicesd.log" || { echo "FAIL: our daemon was not asked for the factory"; exit 1; }
diff -u "$O/apple.txt" "$O/ours.txt" && echo "IDENTICAL"

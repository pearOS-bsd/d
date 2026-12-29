#!/bin/sh
# test/comp-mac.sh [OUTDIR], on a Mac: csd-comp (Apple's CarbonCore, Component Manager) against the Mac's coreservicesd and against ours as a launchd daemon (needs sudo) (CarbonCore takes the service name from CORESERVICESD_SERVICE_NAME); the two outputs must be equal.
set -e
H="$(cd "$(dirname "$0")/.." && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"; O=$(cd "$O" && pwd)
NAME=com.pearos.test.coreservicesd.comp
clang -arch x86_64 -O1 -ffreestanding -fno-builtin -fno-stack-protector "$H/coreservicesd.c" -o "$O/coreservicesd" \
	-framework CoreFoundation -framework CoreServices -framework IOKit -framework DiskArbitration -licucore
clang -arch x86_64 -O1 -ffreestanding -fno-builtin -fno-stack-protector "$H/csd-comp.c" -o "$O/csd-comp" -framework CoreFoundation -framework CoreServices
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
# a component of the user's domain: the client scans ~/Library/Components itself and pushes what it found to the daemon
U="$HOME/Library/Components/PearTest.component"
[ -e "$U" ] && { echo "FAIL: $U exists already"; exit 1; }
mkdir -p "$HOME/Library/Components"
python3 -I "$H/test/mkcomp.py" "$HOME/Library/Components"
rmuser() { rm -f "$U/Contents/Info.plist" "$U/Contents/Resources/PearTest.rsrc"; rmdir "$U/Contents/Resources" "$U/Contents" "$U"; }
trap rmuser EXIT
"$O/csd-comp" > "$O/apple.txt"
grep -q "'tst ''pear''pear'" "$O/apple.txt" || { echo "FAIL: the user's component is not listed with Apple's daemon"; cat "$O/apple.txt"; exit 1; }
# a daemon of the system domain, as coreservicesd is (a job of a user domain is not visible to a runner's shell)
P=/Library/LaunchDaemons/$NAME.plist
sudo install -o root -g wheel -m 644 "$O/$NAME.plist" "$P"
sudo launchctl bootstrap system "$P"
trap 'sudo launchctl bootout system/$NAME 2>/dev/null || true; sudo rm -f "$P"; rmuser' EXIT
CORESERVICESD_SERVICE_NAME=$NAME "$O/csd-comp" > "$O/ours.txt"
echo "== Apple's coreservicesd"; cat "$O/apple.txt"
# our daemon must really have served the run
echo "== ours"; cat "$O/ours.txt"; echo "== our log"; cat "$O/coreservicesd.log" 2>/dev/null || echo "(none)"; sudo launchctl print system/$NAME | grep -E "state|last exit|runs" || true
grep -q 'csd: cacheable factory 00000000' "$O/coreservicesd.log" || { echo "FAIL: our daemon was not asked for the factory"; exit 1; }
diff -u "$O/apple.txt" "$O/ours.txt" && echo "IDENTICAL"

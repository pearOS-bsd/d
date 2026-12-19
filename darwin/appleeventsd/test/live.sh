#!/bin/bash
# Live test on a Mac (a GitHub macOS runner or the Mac VM): the same two programs (aeprobe recv / aeprobe send, Apple's AE.framework) run once
# against Apple's appleeventsd and once against ours (a LaunchDaemon under the name com.pearos.t.aed, selected with the environment variable
# __APPLEEVENTSSERVICENAME that AE.framework reads), and the two outcomes are printed side by side.   sh live.sh WORKDIR   (needs sudo)
set -u
H="$(cd "$(dirname "$0")" && pwd)"; W="${1:-$PWD/live-out}"; mkdir -p "$W"
clang -O1 -fblocks -o "$W/appleeventsd" "$H/../appleeventsd.c" -framework CoreFoundation -Wno-implicit-function-declaration 2>"$W/build-d.log" || { cat "$W/build-d.log"; exit 1; }
clang -O1 -o "$W/aeprobe" "$H/aeprobe.c" -framework CoreFoundation -framework CoreServices -Wno-implicit-function-declaration -Wno-int-conversion 2>"$W/build-p.log" || { cat "$W/build-p.log"; exit 1; }

run() {		# run NAME [ENV=VALUE]: a receiver, then a sender to its pid
	local name="$1"; shift
	env "$@" "$W/aeprobe" recv 25 > "$W/$name.recv" 2>&1 &
	local rp=$!
	sleep 4
	local pid; pid=$(sed -n 's/^recv pid \([0-9]*\).*/\1/p' "$W/$name.recv")
	env "$@" perl -e 'alarm 40; exec @ARGV' "$W/aeprobe" send "${pid:-0}" > "$W/$name.send" 2>&1
	wait $rp 2>/dev/null
	echo "--- $name: sender"; cat "$W/$name.send"; echo "--- $name: receiver"; cat "$W/$name.recv"
}

echo "=== Apple's appleeventsd"
run apple X=1

echo "--- apple: command 600 (copy entitlements) from a plain process"
"$W/aeprobe" ent 2>&1 | tee "$W/apple.ent"

echo "=== ours"
cat > "$W/aed.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>com.pearos.t.aed</string>
<key>ProgramArguments</key><array><string>$W/appleeventsd</string><string>-v</string><string>name=com.pearos.t.aed</string></array>
<key>MachServices</key><dict><key>com.pearos.t.aed</key><true/></dict>
<key>StandardErrorPath</key><string>$W/aed.log</string>
</dict></plist>
PL
sudo cp "$W/aed.plist" /Library/LaunchDaemons/com.pearos.t.aed.plist
sudo chown root:wheel /Library/LaunchDaemons/com.pearos.t.aed.plist
sudo launchctl bootstrap system /Library/LaunchDaemons/com.pearos.t.aed.plist
sleep 2
run ours __APPLEEVENTSSERVICENAME=com.pearos.t.aed
echo "--- ours: the system process (PSN {0, 1}) is the process called loginwindow"
cp "$W/aeprobe" "$W/loginwindow"
env __APPLEEVENTSSERVICENAME=com.pearos.t.aed "$W/loginwindow" recv 25 > "$W/ours.sys.recv" 2>&1 &
sp=$!; sleep 4
env __APPLEEVENTSSERVICENAME=com.pearos.t.aed perl -e 'alarm 40; exec @ARGV' "$W/aeprobe" sendsys > "$W/ours.sys.send" 2>&1
wait $sp 2>/dev/null; cat "$W/ours.sys.send" "$W/ours.sys.recv"
echo "--- ours: command 600"
env __APPLEEVENTSSERVICENAME=com.pearos.t.aed "$W/aeprobe" ent 2>&1 | tee "$W/ours.ent"
echo "--- ours: a launched process (command 700), a lookup that waits for its check-in"
clang -O1 -o "$W/launched" "$H/launched.c" 2>"$W/build-l.log" || cat "$W/build-l.log"
env __APPLEEVENTSSERVICENAME=com.pearos.t.aed perl -e 'alarm 40; exec @ARGV' "$W/launched" 2>&1 | tee "$W/ours.launched"
grep -q "^0 failures" "$W/ours.launched" && echo "LAUNCHED: ok" || { echo "LAUNCHED: FAILED"; LFAIL=1; }
echo "--- our daemon"; cat "$W/aed.log" 2>/dev/null
sudo launchctl bootout system /Library/LaunchDaemons/com.pearos.t.aed.plist
sudo rm -f /Library/LaunchDaemons/com.pearos.t.aed.plist
diff <(sed 's/pid [0-9]*/pid N/' "$W/apple.send") <(sed 's/pid [0-9]*/pid N/' "$W/ours.send") && echo "SENDER: same outcome"
diff <(sed 's/pid [0-9]*/pid N/' "$W/apple.recv") <(sed 's/pid [0-9]*/pid N/' "$W/ours.recv") && echo "RECEIVER: same outcome"
[ -z "${LFAIL:-}" ]

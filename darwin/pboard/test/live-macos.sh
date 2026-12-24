#!/bin/sh
# A/B of the pasteboard daemon on a real macOS (a CI runner, throw-away machine): the same client program (pbclient, the Pasteboard Manager
# of ApplicationServices over CFPasteboard) against Apple's own pboard and then against ours put in its place under launchd.
#   sh live-macos.sh WORKDIR        needs clang; writes WORKDIR/apple.txt, WORKDIR/ours.txt, WORKDIR/evidence.txt; exit 1 when they differ
# "Ours really answered" is shown by launchd's own view of the job (program, pid) and by the daemon's log of the requests it served.
W=${1:?workdir}; H="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$W"; W=$(cd "$W" && pwd)
U=$(id -u); D=gui/$U; E="$W/evidence.txt"
{ clang -fblocks -O1 -Wall -Wno-unused-function -o "$W/pboard" "$H/../pboard.c" "$H/../pbcore.c" &&
  clang -O1 -o "$W/pbclient" "$H/pbclient.c" -framework ApplicationServices -framework CoreFoundation &&
  clang -O1 -fobjc-arc -o "$W/nsclient" "$H/nsclient.m" -framework AppKit; } || exit 2
say() { echo "## $*" | tee -a "$E"; }
job() { launchctl print $D/com.apple.pboard 2>&1 | grep -E 'program =|state =|^\s+pid =|path =' | head -6 | tee -a "$E"; }
scenario() {
	c="$W/pbclient"
	echo "## get (empty or leftover)"; "$c" get
	echo "## set"; "$c" set "hello pearOS"
	echo "## get"; "$c" get
	echo "## set second"; "$c" set "second"
	echo "## get"; "$c" get
	echo "## watch while another process changes it"; "$c" watch 3 & sleep 1; "$c" set "third" > /dev/null; wait
	echo "## get"; "$c" get
	# NSPasteboard (AppKit): the pasteboards applications use, each written by one process and read by another
	n="$W/nsclient"
	for pbn in general drag find font ruler com.pearos.named; do
		echo "## NSPasteboard $pbn: set, then get from another process"; "$n" set $pbn "text for $pbn"; "$n" get $pbn
	done
	echo "## NSPasteboard general: a lazy owner (data on demand) and a reader in another process"
	"$n" lazy general & sleep 1; "$n" get general; wait
	echo "## the owner is gone: the promised data"; "$n" get general
	# every CFPasteboard call (CoreFoundation's tests/parity/pasteboard.c, built by the workflow): promises, resolve, batching, error codes
	[ -n "$PBTEST" ] && { echo "## CFPasteboard"; "$PBTEST" 2>/dev/null; echo "status $?"; }
}
say "domain"; launchctl print $D 2>&1 | head -3 | tee -a "$E"
say "Apple's job before"; job
say "Apple's daemon: scenario"; scenario > "$W/apple.txt" 2>&1; cat "$W/apple.txt" | tee -a "$E" >/dev/null
say "bootout of Apple's job"; launchctl bootout $D/com.apple.pboard 2>&1 | tee -a "$E"; sleep 1
say "job after bootout"; job
cat > "$W/own.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>com.apple.pboard</string>
<key>ProgramArguments</key><array><string>$W/pboard</string><string>-v</string></array>
<key>MachServices</key><dict><key>com.apple.pasteboard.1</key><true/></dict>
<key>StandardErrorPath</key><string>$W/pboard.log</string>
<key>EnableTransactions</key><true/>
</dict></plist>
P
say "bootstrap of ours"; launchctl bootstrap $D "$W/own.plist" 2>&1 | tee -a "$E"; sleep 1
say "our job"; job
say "ours: scenario"; scenario > "$W/ours.txt" 2>&1
say "served by ours (lines of its log)"; wc -l < "$W/pboard.log" | tee -a "$E"; head -20 "$W/pboard.log" | tee -a "$E"
launchctl bootout $D/com.apple.pboard 2>&1 | tee -a "$E"
say "diff Apple / ours"; diff "$W/apple.txt" "$W/ours.txt" | tee -a "$E"; r=$?; [ $r -eq 0 ] && echo "identical" | tee -a "$E"
exit $r

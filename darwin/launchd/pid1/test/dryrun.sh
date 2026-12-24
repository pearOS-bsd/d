#!/bin/sh
# Runs on FreeBSD (CI and the lab), no root needed: `launchd -n -r ROOT` reads the boot tasks and daemons of a small root and prints what it would do.
# usage: sh test/dryrun.sh PATH/TO/launchd
set -e
L=$(realpath "$1"); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/System/Library/xpc" "$T/System/Library/LaunchDaemons"
pl() { printf '<?xml version="1.0" encoding="UTF-8"?>\n<plist version="1.0">\n%s\n</plist>\n' "$1"; }
pl '<dict><key>Boot</key><dict><key>zz-first</key><dict><key>ProgramArguments</key><array><string>/bin/true</string></array></dict><key>aa-second</key><dict><key>ProgramArguments</key><array><string>/bin/true</string></array></dict></dict></dict>' > "$T/System/Library/xpc/launchd.plist"
d="$T/System/Library/LaunchDaemons"
pl '<dict><key>Label</key><string>t.run &amp; keep</string><key>ProgramArguments</key><array><string>/bin/sleep</string><string>1</string></array><key>RunAtLoad</key><true/><key>KeepAlive</key><true/></dict>' > "$d/a.plist"
pl '<dict><key>Label</key><string>t.mach</string><key>Program</key><string>/bin/true</string><key>MachServices</key><dict><key>t.mach</key><true/></dict></dict>' > "$d/b.plist"
pl '<dict><key>Label</key><string>t.off</string><key>Program</key><string>/bin/true</string><key>Disabled</key><true/></dict>' > "$d/c.plist"
pl '<dict><key>Label</key><string>t.timed</string><key>Program</key><string>/bin/true</string><key>StartCalendarInterval</key><dict><key>Minute</key><integer>30</integer></dict></dict>' > "$d/d.plist"
echo 'not xml' > "$d/e.plist"
"$L" -n -r "$T" > "$T/out"
bad=0
has() { grep -qF "$1" "$T/out" || { echo "FAIL: missing: $1"; bad=1; }; }
has 'Boot task zz-first'
has 'job t.run & keep: /bin/sleep RunAtLoad KeepAlive'
has 'job t.mach: MachServices, left to the Mach launchd'
has 'job t.timed: /bin/true timed'
has 'e.plist: not a property list'
grep -q 't\.off' "$T/out" && { echo "FAIL: a disabled job was loaded"; bad=1; }
[ "$(grep -n 'task zz-first' "$T/out" | cut -d: -f1)" -lt "$(grep -n 'task aa-second' "$T/out" | cut -d: -f1)" ] || { echo "FAIL: the boot tasks are not in the order of the file"; bad=1; }
[ $bad = 0 ] && echo "dry run: ok" || { cat "$T/out"; exit 1; }

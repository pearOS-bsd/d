#!/bin/sh
# CI test of the inventory tool on a synthetic fixture (labels only, content written by us, no Apple file): sh test/run.sh
H="$(cd "$(dirname "$0")" && pwd)"; O="${TMPDIR:-/tmp}/svcinv-test.$$"; mkdir -p "$O/repos"
python3 "$H/../build-table.py" --mac "$H/fixture" --repos "$O/repos" --out "$O/out" > "$O/summary.txt" || exit 1
T="$O/out/services.tsv"; fail=0
chk() { grep -P "$1" "$T" > /dev/null || { echo "FAIL: $2"; fail=1; }; }
head -1 "$T" | grep -q '^tier	kind	class	subclass	label	' || { echo "FAIL: header"; fail=1; }
chk 'daemon\tcloud\t[^\t]*\tcom.apple.apsd\t' 'apsd is cloud'
chk 'agent\tcloud\t[^\t]*\tcom.apple.accountsd\t.*\tabsent' 'accountsd is cloud and absent'
chk 'daemon\tcore\t[^\t]*\tcom.apple.cfprefsd.xpc.daemon\t' 'cfprefsd is core'
chk 'daemon\thardware\t[^\t]*\tcom.apple.aned\t' 'aned is hardware (LimitLoadToHardware)'
chk 'daemon\tcore\t[^\t]*\tcom.apple.syslogd\t.*freebsd-native' 'syslogd is done by FreeBSD'
chk 'xpc\tcloud\t[^\t]*\tcom.apple.example.cloudsettings.xpc\t' 'an XPC service of CloudSettings is cloud'
chk 'agent\tfeature\t[^\t]*\tcom.apple.example.thing\t' 'the default class is feature'
grep -q 'com.apple.apsd	reply' "$O/out/shell-system.tab" || { echo "FAIL: shell table system"; fail=1; }
grep -q 'com.apple.accountsd.accountmanager	reply' "$O/out/shell-user.tab" || { echo "FAIL: shell table user"; fail=1; }
rm -rf "$O"; [ $fail = 0 ] && echo "PASS services-inventory fixture"; exit $fail

#!/bin/sh
# sh mac.sh WORKDIR  (on a Mac, sudo without a password): one client, the same request to Apple's sysmond and to ours under another name; the rows must match
set -e
H="$(cd "$(dirname "$0")" && pwd)"; W="$1"; mkdir -p "$W"; W="$(cd "$W" && pwd)"
L=com.pearos.sysmondtest
E=com.apple.sysmond.client
clang -w -fblocks "$H/client.c" -o "$W/client-unentitled"
sign() {
	# a new file each time: the kernel keeps the old signature of a file that has run, and kills it
	rm -f "$W/client"; cp "$W/client-unentitled" "$W/client"
	printf '<plist version="1.0"><dict><key>%s</key><true/></dict></plist>\n' "$E" > "$W/ent.plist"
	codesign -s - -f --entitlements "$W/ent.plist" "$W/client"
}
sign
# a Mac that enforces AMFI (the hosted runners) kills an ad-hoc signed program with an entitlement of Apple: Apple's sysmond
# cannot be asked there, so ours is built with an entitlement of our own and only ours is asked
apple=1
st=0; "$W/client" >/dev/null 2>&1 || st=$?
if [ $st = 137 ]; then apple=0; E=org.pearos.sysmond.client; sign; fi
clang -w -fblocks -DSERVICE="\"$L\"" -DENTITLEMENT="\"$E\"" "$H/../sysmond.c" "$H/../../common/csent.c" -o "$W/sysmond"
printf '<plist version="1.0"><dict><key>Label</key><string>%s</string><key>ProgramArguments</key><array><string>%s</string></array><key>MachServices</key><dict><key>%s</key><true/></dict></dict></plist>\n' "$L" "$W/sysmond" "$L" > "$W/job.plist"
T=/private/tmp/$L.plist
sudo cp "$W/job.plist" $T; sudo chown root:wheel $T
sudo launchctl bootstrap system $T
sleep 30 & P=$!
trap 'sudo launchctl bootout system/$L || true; sudo rm -f $T; kill $P || true' EXIT
"$W/client" $L $P > "$W/ours.txt"
if [ $apple = 1 ]; then
	"$W/client" com.apple.sysmond $P > "$W/apple.txt"
	diff "$W/apple.txt" "$W/ours.txt"
	echo "IDENTICAL rows ($(wc -l < "$W/ours.txt") lines)"
else
	[ "$(wc -l < "$W/ours.txt")" -gt 5 ]
	echo "::warning::AMFI kills the entitled client here: not compared with Apple's sysmond; ours answered"
	cat "$W/ours.txt"
fi
if "$W/client-unentitled" $L $P > "$W/denied.txt" 2>&1; then echo "an unentitled client was answered"; exit 1; fi
echo "DENIED without the entitlement"

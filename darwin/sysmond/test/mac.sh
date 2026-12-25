#!/bin/sh
# sh mac.sh WORKDIR  (on a Mac, sudo without a password): one client, the same request to Apple's sysmond and to ours under another name; the rows must match
set -e
H="$(cd "$(dirname "$0")" && pwd)"; W="$1"; mkdir -p "$W"; W="$(cd "$W" && pwd)"
L=com.pearos.sysmondtest
E=com.apple.sysmond.client
clang -w -fblocks "$H/client.c" -o "$W/client-unentitled"
sign() {
	# a new name each time: the kernel remembers the signature of a path that has run, and kills another one there
	C="$W/client-$1"; rm -f "$C"; cp "$W/client-unentitled" "$C"
	printf '<plist version="1.0"><dict><key>%s</key><true/></dict></plist>\n' "$E" > "$W/ent-$1.plist"
	codesign -s - -f -i "org.pearos.sysmond.$1" --entitlements "$W/ent-$1.plist" "$C"
}
sign apple
# a Mac that enforces AMFI (the hosted runners) kills an ad-hoc signed program with an entitlement of Apple: Apple's sysmond
# cannot be asked there, so ours is built with an entitlement of our own and only ours is asked
apple=1
st=0; "$C" >/dev/null 2>&1 || st=$?
if [ $st = 137 ]; then
	apple=0; E=org.pearos.sysmond.client; sign own
	st=0; "$C" >/dev/null 2>&1 || st=$?
	if [ $st = 137 ]; then
		# some hosted runners kill an ad-hoc signed program with our own entitlement too: no client can be run there.
		# Say which signatures run, and do not pretend that sysmond was checked
		for k in linker-signed adhoc-plain; do
			P="$W/probe-$k"; rm -f "$P"; cp "$W/client-unentitled" "$P"
			[ $k = adhoc-plain ] && codesign -s - -f "$P"
			r=0; "$P" >/dev/null 2>&1 || r=$?; echo "probe $k: status $r"
		done
		echo "::warning::this runner kills every entitled ad-hoc client: sysmond was built but NOT checked here"
		exit 0
	fi
fi
clang -w -fblocks -DSERVICE="\"$L\"" -DENTITLEMENT="\"$E\"" "$H/../sysmond.c" "$H/../../common/csent.c" -o "$W/sysmond"
printf '<plist version="1.0"><dict><key>Label</key><string>%s</string><key>ProgramArguments</key><array><string>%s</string></array><key>MachServices</key><dict><key>%s</key><true/></dict></dict></plist>\n' "$L" "$W/sysmond" "$L" > "$W/job.plist"
T=/private/tmp/$L.plist
sudo cp "$W/job.plist" $T; sudo chown root:wheel $T
sudo launchctl bootstrap system $T
sleep 30 & P=$!
trap 'sudo launchctl bootout system/$L || true; sudo rm -f $T; kill $P || true' EXIT
"$C" $L $P > "$W/ours.txt"
if [ $apple = 1 ]; then
	"$C" com.apple.sysmond $P > "$W/apple.txt"
	diff "$W/apple.txt" "$W/ours.txt"
	echo "IDENTICAL rows ($(wc -l < "$W/ours.txt") lines)"
else
	[ "$(wc -l < "$W/ours.txt")" -gt 5 ]
	echo "::warning::AMFI kills the entitled client here: not compared with Apple's sysmond; ours answered"
	cat "$W/ours.txt"
fi
if "$W/client-unentitled" $L $P > "$W/denied.txt" 2>&1; then echo "an unentitled client was answered"; exit 1; fi
echo "DENIED without the entitlement"

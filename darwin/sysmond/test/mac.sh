#!/bin/sh
# sh mac.sh WORKDIR  (on a Mac, sudo without a password): one client, the same request to Apple's sysmond and to ours under another name; the rows must match
set -e
H="$(cd "$(dirname "$0")" && pwd)"; W="$1"; mkdir -p "$W"; W="$(cd "$W" && pwd)"
L=com.pearos.sysmondtest
clang -w -fblocks -DSERVICE="\"$L\"" "$H/../sysmond.c" "$H/../../common/csent.c" -o "$W/sysmond"
clang -w -fblocks "$H/client.c" -o "$W/client"
cp "$W/client" "$W/client-unentitled"
printf '<plist version="1.0"><dict><key>com.apple.sysmond.client</key><true/></dict></plist>\n' > "$W/ent.plist"
codesign -s - -f --entitlements "$W/ent.plist" "$W/client"
printf '<plist version="1.0"><dict><key>Label</key><string>%s</string><key>ProgramArguments</key><array><string>%s</string></array><key>MachServices</key><dict><key>%s</key><true/></dict></dict></plist>\n' "$L" "$W/sysmond" "$L" > "$W/job.plist"
T=/private/tmp/$L.plist
sudo cp "$W/job.plist" $T; sudo chown root:wheel $T
sudo launchctl bootstrap system $T
sleep 30 & P=$!
trap 'sudo launchctl bootout system/$L || true; sudo rm -f $T; kill $P || true' EXIT
"$W/client" com.apple.sysmond $P > "$W/apple.txt"
"$W/client" $L $P > "$W/ours.txt"
diff "$W/apple.txt" "$W/ours.txt"
echo "IDENTICAL rows ($(wc -l < "$W/ours.txt") lines)"
if "$W/client-unentitled" $L $P > "$W/denied.txt" 2>&1; then echo "an unentitled client was answered"; exit 1; fi
echo "DENIED without the entitlement"

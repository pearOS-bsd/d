#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Differential test on a Mac: rbcli against Apple's runningboardd and against ours (a system job that serves another name).  Needs clang and sudo
# (SUDO_PASSWORD for a sudo that asks).  The entitled client is compared too when the Mac runs it (SIP off: ad-hoc signed private entitlements);
# exit 0 = no difference.   sh test/diff.sh [OUTDIR]
T=$(cd "$(dirname "$0")" && pwd); H=$(cd "$T/.." && pwd); O=${1:-$(mktemp -d)}; mkdir -p $O; cd $O || exit 1
clang -w -fno-objc-arc -framework Foundation -o rbcli $T/rbcli.m || exit 1
clang -w -fno-objc-arc -framework Foundation -dynamiclib -o rbxl.dylib $T/rbxl.m || exit 1
clang -fblocks -O1 -w -Werror=implicit-function-declaration -o runningboardd $H/runningboardd.c || exit 1
cp rbcli rbcli-e; codesign -f -s - --entitlements $T/rbcli.entitlements rbcli-e
NAME=com.pearos.t.rb
cat > $NAME.plist <<PL
<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>Label</key><string>$NAME</string><key>ProgramArguments</key><array><string>$PWD/runningboardd</string><string>$NAME.service</string></array><key>MachServices</key><dict><key>$NAME.service</key><true/></dict><key>StandardErrorPath</key><string>$PWD/ours.log</string></dict></plist>
PL
if [ -n "$SUDO_PASSWORD" ]; then s() { echo "$SUDO_PASSWORD" | sudo -S -p "" "$@"; }; else s() { sudo "$@"; }; fi
t() { perl -e 'alarm 60; exec @ARGV' "$@"; }
s cp $NAME.plist /tmp/$NAME.plist; s chown root:wheel /tmp/$NAME.plist; s chmod 644 /tmp/$NAME.plist
s launchctl bootstrap system /tmp/$NAME.plist || exit 1
trap 's launchctl bootout system/$NAME; s rm -f /tmp/$NAME.plist' EXIT
# not compared: the list of all assertions (the whole machine's), pids
norm() { awk '/^== /{skip=/descsByPid/} !skip' $1 | sed -E 's/0x[0-9a-f]+/X/g; s/\):[0-9]+\]/):N]/g; s/process [0-9]+ does/process N does/; s/rbcli-e|rbcli/C/g'; }
rc=0
for v in plain entitled; do b=rbcli; [ $v = entitled ] && b=rbcli-e
  t ./$b > apple-$v.out 2>&1; st=$?
  if [ $v = entitled ] && [ $st = 137 ]; then echo "entitled: not run (this Mac kills ad-hoc signed private entitlements)"; continue; fi
  t env RBS_SERVICE=$NAME.service DYLD_INSERT_LIBRARIES=$PWD/rbxl.dylib ./$b > ours-$v.out 2>&1; echo "$v: apple status $st, ours status $?"
  norm apple-$v.out > a.n; norm ours-$v.out > o.n
  if diff a.n o.n; then echo "$v: IDENTICAL ($(grep -c '^== ' a.n) calls)"; else echo "$v: DIFFERENT (< Apple, > ours)"; rc=1; fi
done
exit $rc

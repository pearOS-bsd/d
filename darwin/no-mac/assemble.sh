#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Puts together the root that m2.sh runs in, from files that were all built from source:
#   sh assemble.sh LIBS DREPO DNOTED ROOT IOKIT
#   LIBS    the OUT directory of libsystem/tools/build.sh (+ umbrella.sh, small-libs.sh, compiler-rt.sh), libdispatch, libxpc, libobjc and libcxx build.sh:
#           holds usr/lib/dyld, libSystem.B.dylib, libobjc.A.dylib, libc++*.dylib and usr/lib/system/*
#   IOKIT   a checkout of pearOS-bsd/IOKit (the job plist of hid-stub); hid-stub/build.sh wrote hid-stub and hidtest to DNOTED
#   DREPO   a checkout of pearOS-bsd/d (the launchd source and the job plists)
#   DNOTED  where distnoted/build.sh, opendirectoryd/build.sh, runningboardd/build.sh and tccd/build.sh, lsd-stub/build.sh wrote distnoted, dntest, opendirectoryd, odtest, runningboardd, rbtest, tccd, tcctest, lsd-stub and lsdtest;  launchd, lookuptest, notifyd and notifytest are built here (make)
# Lists, at the end, the symbols that a Mach-O of the root imports and no dylib of the root exports (names only): these must be none.
set -e
L=$1; D=$2; N=$3; R=$4; K=$5
[ -n "$K" ] || { echo "usage: $0 LIBS DREPO DNOTED ROOT IOKIT"; exit 1; }
rm -rf $R/usr/lib; mkdir -p $R/var/log $R/usr/lib $R/usr/libexec/pearos/jobs $R/tmp $R/dev $R/var/run/pearos-jobs $R/etc
cp -R $L/usr/lib/dyld $L/usr/lib/libSystem.B.dylib $L/usr/lib/libobjc*.dylib $L/usr/lib/libc++* $L/usr/lib/system $R/usr/lib/
(cd $D/darwin/launchd && make launchd lookuptest >/dev/null)
(cd $D/darwin/notifyd && make notifyd notifytest >/dev/null)
(cd $D/darwin/wsbridge && make wsbridge wstest >/dev/null)
cp $D/darwin/launchd/launchd $D/darwin/launchd/lookuptest $D/darwin/notifyd/notifyd $D/darwin/notifyd/notifytest $N/distnoted $N/dntest $N/opendirectoryd $N/odtest $N/runningboardd $N/rbtest $N/tccd $N/tcctest $N/lsd-stub $N/lsdtest $N/hid-stub $N/hidtest $D/darwin/wsbridge/wsbridge $D/darwin/wsbridge/wstest $R/usr/libexec/pearos/
cp $D/darwin/distnoted/launchd/com.apple.distnoted.xpc.daemon.plist $D/darwin/opendirectoryd/launchd/com.apple.opendirectoryd.plist $D/darwin/runningboardd/launchd/com.apple.runningboardd.plist $D/darwin/tccd/launchd/com.apple.tccd.system.plist $D/darwin/lsd-stub/launchd/com.apple.coreservices.launchservicesd.plist $D/darwin/wsbridge/launchd/com.apple.windowserver.active.plist $K/hid-stub/launchd/com.apple.iohideventsystem.plist $R/usr/libexec/pearos/jobs/
# opendirectoryd reads the accounts of the root it runs in
printf 'root:*:0:0:Charlie &:/root:/bin/sh\nnobody:*:65534:65534:Unprivileged user:/nonexistent:/usr/sbin/nologin\n' > $R/etc/passwd
printf 'wheel:*:0:root\nnobody:*:65534:\n' > $R/etc/group
NM=${NM:-/usr/local/llvm21/bin/llvm-nm}; T=$(mktemp -d)
find $R -name "*.dylib" -type f | while read f; do $NM -gU $f 2>/dev/null; done | awk '{print $NF}' | sort -u > $T/all.exp
for f in $(find $R -type f \( -name "*.dylib" -o -path "*/libexec/pearos/*" \) ! -name "*.plist"); do
	# a weak import (tccd's libsqlite3) may be missing: the program tests for it and answers without; it is a note on stderr, not a failure
	$NM -m -u $f 2>/dev/null | awk '$2 == "weak" {print $4}' | sort -u | comm -23 - $T/all.exp | sed "s|^|note: ${f#$R/}: weak import, absent from the root: |" >&2
	m=$($NM -m -u $f 2>/dev/null | awk '$2 == "external" {print $3}' | sort -u | comm -23 - $T/all.exp)
	[ -z "$m" ] || { echo "== ${f#$R/}: $(echo "$m" | wc -l | tr -d ' ') imports that nothing in the root exports"; echo "$m" | tr '\n' ' '; echo; }
done
rm -rf $T

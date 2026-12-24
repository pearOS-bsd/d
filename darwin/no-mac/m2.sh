#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# No-Mac milestone M2: our launchd starts our notifyd (at load) and our distnoted (on demand), and clients talk to them, in a root that holds no file of Apple's.
# As root on a FreeBSD with darwinator loaded (the lab VM or an image of pearOS booted WITHOUT the cache disk), ROOT made by
# d/darwin/no-mac/assemble.sh (dyld, libSystem and the libraries beside it, libobjc, libc++, launchd, distnoted, dntest, lookuptest):
#   sh m2.sh ROOT OUTDIR   -> OUTDIR/{launchd.log,dntest.log,files.txt,maps.txt,times.txt,root-files.txt}; exit 0 = every step passed
# It sets kern.darwinator.dyld=1, use_cache=0 and disables the binmisc handlers of Mach-O during the run and restores them at the end.
R=$(cd "$1" && pwd) || exit 1; O=$2
[ -n "$O" ] || { echo "usage: $0 ROOT OUTDIR"; exit 1; }
mkdir -p $O $R/tmp $R/dev; chmod 1777 $R/tmp
mount | grep -q " $R/dev " || mount -t devfs devfs $R/dev
oldc=$(sysctl -n kern.darwinator.use_cache); oldd=$(sysctl -n kern.darwinator.dyld)
bm=0; binmiscctl lookup macho64 >/dev/null 2>&1 && bm=1
[ $bm = 1 ] && { binmiscctl disable macho64; binmiscctl disable machofat; } 2>/dev/null
sysctl kern.darwinator.dyld=1 kern.darwinator.use_cache=0 >/dev/null
cleanup() {
	[ -n "$lpid" ] && { for c in $(pgrep -P $lpid); do kill $c 2>/dev/null; done; kill $lpid 2>/dev/null; }; sleep 1
	sysctl kern.darwinator.use_cache=$oldc kern.darwinator.dyld=$oldd >/dev/null
	[ $bm = 1 ] && { binmiscctl enable macho64; binmiscctl enable machofat; } 2>/dev/null
	umount $R/dev 2>/dev/null
}
trap cleanup EXIT
ms() { date +%s%N | sed 's/......$//'; }	# milliseconds
: > $O/times.txt
t0=$(ms)
ktrace -i -f $O/m2.ktrace -t n chroot $R /usr/libexec/pearos/launchd /usr/libexec/pearos/notifyd /usr/libexec/pearos/jobs/com.apple.distnoted.xpc.daemon.plist /usr/libexec/pearos/jobs/com.apple.opendirectoryd.plist /usr/libexec/pearos/jobs/com.apple.runningboardd.plist /usr/libexec/pearos/jobs/com.apple.tccd.system.plist /usr/libexec/pearos/jobs/com.apple.coreservices.launchservicesd.plist /usr/libexec/pearos/jobs/com.apple.windowserver.active.plist /usr/libexec/pearos/jobs/com.apple.iohideventsystem.plist > $O/launchd.log 2>&1 &
lpid=$!
# launchd is up when its bootstrap port answers: lookuptest asks it for a name it does not have (answer: not found) 
n=0; while :; do chroot $R /usr/libexec/pearos/lookuptest com.pearos.none > $O/lookup.log 2>&1; grep -q "bootstrap_look_up: kr" $O/lookup.log && break; n=$((n + 1)); [ $n -gt 50 ] && break; sleep 0.1; done
t1=$(ms); echo "launchd up (first look-up answered): $((t1 - t0)) ms" >> $O/times.txt
# the client's first message makes launchd start distnoted (on demand: its names exist, the program starts at the first look-up)
chroot $R /usr/libexec/pearos/dntest > $O/dntest.log 2>&1; st=$?
t2=$(ms); echo "dntest finished (status $st): $((t2 - t1)) ms after launchd was up, $((t2 - t0)) ms in all" >> $O/times.txt
# notifyd (started by launchd at load, as in the image) against the real Libnotify of libsystem_notify: the notify(3) calls
t3=$(ms); chroot $R /usr/libexec/pearos/notifytest > $O/notifytest.log 2>&1; nst=$?
t4=$(ms); echo "notifytest finished (status $nst): $((t4 - t3)) ms" >> $O/times.txt
# opendirectoryd (started on demand by the first message to its pipe): odtest sends the requests Libinfo sends
t5=$(ms); chroot $R /usr/libexec/pearos/odtest > $O/odtest.log 2>&1; ost=$?
t6=$(ms); echo "odtest finished (status $ost), including the on-demand start of opendirectoryd: $((t6 - t5)) ms" >> $O/times.txt
# runningboardd: a look-up of its service makes launchd start it
t7=$(ms); chroot $R /usr/libexec/pearos/lookuptest com.apple.runningboard > $O/rb-lookup.log 2>&1; rst=$?; sleep 0.5
t8=$(ms); echo "runningboardd look-up (status $rst): $((t8 - t7)) ms" >> $O/times.txt
# runningboardd wire client (libxpc only): the selectors RBSConnection sends, over the connection to com.apple.runningboard
t9=$(ms); chroot $R /usr/libexec/pearos/rbtest > $O/rbtest.log 2>&1; bst=$?
t10=$(ms); echo "rbtest finished (status $bst): $((t10 - t9)) ms" >> $O/times.txt
# tccd (system instance, started on demand by the first message): tcctest sends the requests libTCC sends, over libxpc alone
t11=$(ms); chroot $R /usr/libexec/pearos/tcctest > $O/tcctest.log 2>&1; tst=$?
t12=$(ms); echo "tcctest finished (status $tst), including the on-demand start of tccd: $((t12 - t11)) ms" >> $O/times.txt
# lsd-stub (the launchservicesd job, started on demand): lsdtest sends the LaunchServices commands 100, 110 and 505 over libxpc alone
t13=$(ms); chroot $R /usr/libexec/pearos/lsdtest > $O/lsdtest.log 2>&1; lst=$?
t14=$(ms); echo "lsdtest finished (status $lst), including the on-demand start of lsd-stub: $((t14 - t13)) ms" >> $O/times.txt
# hid-stub (the com.apple.iohideventsystem job): hidtest sends the open and one more routine with Mach calls alone
t15=$(ms); chroot $R /usr/libexec/pearos/hidtest > $O/hidtest.log 2>&1; hst=$?
t16=$(ms); echo "hidtest finished (status $hst), including the on-demand start of hid-stub: $((t16 - t15)) ms" >> $O/times.txt
# wsbridge (the com.apple.windowserver.active job): wstest sends SkyLight's 29000 and 29010 with no window server on the socket, then with a stand-in
t17=$(ms); chroot $R /usr/libexec/pearos/wstest > $O/wstest.log 2>&1; wst=$?
t18=$(ms); echo "wstest finished (status $wst), including the on-demand start of wsbridge: $((t18 - t17)) ms" >> $O/times.txt
dp=$(pgrep -P $lpid | head -1)
[ -n "$dp" ] && procstat -v $dp 2>/dev/null | awk '$NF ~ /^\// {print $NF}' | sort -u > $O/maps.txt
ps ax -o pid,command | grep -E "pearos/(launchd|distnoted|opendirectoryd|runningboardd|tccd|hid-stub|wsbridge)" | grep -v grep > $O/ps.txt
echo "-- launchd.log"; cat $O/launchd.log; cat $O/dntest.log $O/notifytest.log $O/odtest.log $O/rb-lookup.log $O/rbtest.log $O/tcctest.log $O/lsdtest.log $O/hidtest.log $O/wstest.log $O/times.txt
for c in $(pgrep -P $lpid); do kill $c 2>/dev/null; done; kill $lpid 2>/dev/null; sleep 1
kdump -f $O/m2.ktrace 2>/dev/null | sed -n 's/.*NAMI  "\(.*\)"/\1/p' | sort -u > $O/files.txt
(cd $R && find . -type f ! -path "./tmp/*" | sort | xargs sha256 -r) > $O/root-files.txt
chmod -R a+rX $O
[ ! -e $R/System ] || { echo "FAIL: $R/System exists"; exit 1; }
grep -q "ALL PASSED" $O/dntest.log || { echo "FAIL: dntest"; exit 1; }
[ $nst = 0 ] || { echo "FAIL: notifytest"; exit 1; }
grep -q "^getpwuid: rc 0 version=2 pw_name=root pw_uid=0 pw_gid=0 error=0" $O/odtest.log || { echo "FAIL: odtest getpwuid"; exit 1; }
grep -q "^getpwnam: rc 0 version=2 pw_name=root pw_uid=0 pw_gid=0 error=0" $O/odtest.log || { echo "FAIL: odtest getpwnam"; exit 1; }
grep -q "^getgrgid: rc 0 version=2 gr_name=wheel gr_gid=0 error=0" $O/odtest.log || { echo "FAIL: odtest getgrgid"; exit 1; }
grep -q "^no_such_rpc: rc 5" $O/odtest.log || { echo "FAIL: odtest unserved call"; exit 1; }
[ $rst = 0 ] || { echo "FAIL: look-up of com.apple.runningboard"; exit 1; }
[ $bst = 0 ] || { echo "FAIL: rbtest"; exit 1; }
grep -q "^handshakeWithRequest:: reply dictionary response=RBSHandshakeResponse .* identity=RBSOpaqueProcessIdentity handle-pid-is-mine=1 bundle=RBSProcessBundle" $O/rbtest.log || { echo "FAIL: rbtest handshake"; exit 1; }
grep -q "^saveEndowment:withError:: reply dictionary return-value=bool 1" $O/rbtest.log || { echo "FAIL: rbtest saveEndowment"; exit 1; }
grep -q "^lookupHandleForPredicate:error: reply dictionary no handle" $O/rbtest.log	# refused without com.apple.runningboard.process-state, as on the Mac || { echo "FAIL: rbtest lookupHandle"; exit 1; }
grep -q "^no_such_selector:: reply dictionary archive=yes error-index=yes" $O/rbtest.log || { echo "FAIL: rbtest unserved selector"; exit 1; }
[ $tst = 0 ] || { echo "FAIL: tcctest"; exit 1; }
grep -q "^preflight ListenEvent: keys=[0-9]* result=- preflight_unknown=1 auth_value=1u auth_reason=5u " $O/tcctest.log || { echo "FAIL: tcctest preflight unknown"; exit 1; }
grep -q "^preflight DeveloperTool: keys=[0-9]* result=0 .*auth_value=0u auth_reason=5u " $O/tcctest.log || { echo "FAIL: tcctest service policy"; exit 1; }
grep -q "^preflight bogus service: .* auth_error_code=2u auth_error_string=Invalid Service Name: kTCCServiceBogus" $O/tcctest.log || { echo "FAIL: tcctest invalid service"; exit 1; }
grep -q "^unknown function: keys=0 " $O/tcctest.log || { echo "FAIL: tcctest unknown function"; exit 1; }
grep -q "pearos/tccd" $O/ps.txt || { echo "FAIL: tccd not started by launchd"; exit 1; }
grep -q "pearos/runningboardd" $O/ps.txt || { echo "FAIL: runningboardd not started by launchd"; exit 1; }
grep -q "pearos/opendirectoryd" $O/ps.txt || { echo "FAIL: opendirectoryd not started by launchd"; exit 1; }
[ $lst = 0 ] || { echo "FAIL: lsdtest"; exit 1; }
grep -q "^check-in (100): keys=[0-9]* success=1 serverversion=5u" $O/lsdtest.log || { echo "FAIL: lsdtest check-in"; exit 1; }
grep -q "^info page (110): keys=[0-9]* success=1 lsinfopage=shmem" $O/lsdtest.log || { echo "FAIL: lsdtest info page"; exit 1; }
grep -q "^unknown application (505): keys=[0-9]* success=0" $O/lsdtest.log || { echo "FAIL: lsdtest 505"; exit 1; }
[ $hst = 0 ] && grep -q "^ALL PASSED" $O/hidtest.log || { echo "FAIL: hidtest"; exit 1; }
[ $wst = 0 ] && grep -q "^ALL PASSED" $O/wstest.log || { echo "FAIL: wstest"; exit 1; }
grep -q "pearos/hid-stub" $O/ps.txt || { echo "FAIL: hid-stub not started by launchd"; exit 1; }
grep -q "pearos/wsbridge" $O/ps.txt || { echo "FAIL: wsbridge not started by launchd"; exit 1; }
echo "OK: launchd, notifyd, distnoted, opendirectoryd, runningboardd, tccd, lsd-stub, hid-stub, wsbridge and their clients (odtest, rbtest, tcctest, lsdtest: libxpc only; hidtest, wstest: Mach calls only) ran in a root with $(wc -l < $O/root-files.txt | tr -d ' ') files, none of them Apple's"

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
ktrace -i -f $O/m2.ktrace -t n chroot $R /usr/libexec/pearos/launchd /usr/libexec/pearos/notifyd /usr/libexec/pearos/jobs/com.apple.distnoted.xpc.daemon.plist > $O/launchd.log 2>&1 &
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
dp=$(pgrep -P $lpid | head -1)
[ -n "$dp" ] && procstat -v $dp 2>/dev/null | awk '$NF ~ /^\// {print $NF}' | sort -u > $O/maps.txt
ps ax -o pid,command | grep -E "pearos/(launchd|distnoted)" | grep -v grep > $O/ps.txt
cat $O/dntest.log $O/notifytest.log $O/times.txt
for c in $(pgrep -P $lpid); do kill $c 2>/dev/null; done; kill $lpid 2>/dev/null; sleep 1
kdump -f $O/m2.ktrace 2>/dev/null | sed -n 's/.*NAMI  "\(.*\)"/\1/p' | sort -u > $O/files.txt
(cd $R && find . -type f ! -path "./tmp/*" | sort | xargs sha256 -r) > $O/root-files.txt
chmod -R a+rX $O
[ ! -e $R/System ] || { echo "FAIL: $R/System exists"; exit 1; }
grep -q "ALL PASSED" $O/dntest.log || { echo "FAIL: dntest"; exit 1; }
[ $nst = 0 ] || { echo "FAIL: notifytest"; exit 1; }
echo "OK: launchd, distnoted and a client ran in a root with $(wc -l < $O/root-files.txt | tr -d ' ') files, none of them Apple's"

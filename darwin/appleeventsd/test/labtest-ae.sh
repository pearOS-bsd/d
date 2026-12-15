#!/bin/sh
# FreeBSD lab test of the lookup (command 300): d's launchd serves our appleeventsd, two copies of aeprobe (Apple's AE.framework from the
# dyld cache) send an Apple Event from one to the other.  sh labtest-ae.sh WORKDIR D_OUT LSOUT
# WORKDIR holds out/appleeventsd and out/aeprobe (build: sh appleeventsd/build.sh out; sh common/build-objc.sh out/aeprobe appleeventsd/test/aeprobe.c)
W=${1:-/root/wf-appleevents}; D=${2:-/root/ccbuild/ds2/out}; LS=${3:-/root/ccbuild/lsout}
J=/root/ccbuild/LaunchServices/launchd/com.apple.coreservices.launchservicesd.plist
T=$W/jobs
kldstat -q -m darwinator || { echo "darwinator not loaded"; exit 1; }
sysctl kern.darwinator.dyld=1 kern.darwinator.two_volumes=2 >/dev/null
rm -rf $T; mkdir -p $T
sed -e "s|<string>/usr/libexec/pearos/appleeventsd</string>|<string>/usr/bin/env</string><string>$W/out/appleeventsd</string><string>-v</string>|" $W/aed.plist > $T/aed.plist
sed -e "s|<string>/usr/libexec/pearos/launchservicesd</string>|<string>$LS/launchservicesd</string>|" $J > $T/ls.plist
(cd /tmp; nohup $D/launchd/launchd $D/notifyd/notifyd $T/*.plist > $W/launchd.log 2>&1 & echo $! > $W/launchd.pid)
sleep 3
(cd $W/out; ./aeprobe recv 25 > $W/recv.log 2>&1 & echo $! > $W/recv.pid)
sleep 6
cat $W/recv.log
RP=$(sed -n 's/^recv pid \([0-9]*\).*/\1/p' $W/recv.log)
echo "== send to pid $RP"; (cd $W/out; timeout 30 ./aeprobe send $RP)
sleep 3; echo "== receiver"; cat $W/recv.log
echo "== daemon"; grep appleeventsd $W/launchd.log | head -20
kill $(cat $W/recv.pid) 2>/dev/null; kill -9 $(cat $W/launchd.pid) 2>/dev/null; pkill -9 -f "$W/out/appleeventsd"

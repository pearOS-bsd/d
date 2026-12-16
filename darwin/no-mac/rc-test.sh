#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# No-Mac M2, step "lab boot": the rc script of the image (iso/overlay/etc-rc.d-wsbsd_nomac) starts our launchd in the no-Apple root, as the boot of an image with no MACCACHE disk would.
#   sh rc-test.sh RCSCRIPT ROOT OUTDIR      (as root, darwinator loaded, ROOT made by assemble.sh); exit 0 = every check passed
RC=$1; R=$(cd "$2" && pwd) || exit 1; O=$3
[ -f "$RC" ] && [ -n "$O" ] || { echo "usage: $0 RCSCRIPT ROOT OUTDIR"; exit 1; }
mkdir -p $O
ms() { date +%s%N | sed 's/......$//'; }
rcrun() { env wsbsd_nomac_enable=YES wsbsd_nomac_root=$R sh $RC "$@"; }
c0=$(sysctl -n kern.darwinator.use_cache); d0=$(sysctl -n kern.darwinator.dyld)
# 1. the script is off by default
env wsbsd_nomac_root=$R sh $RC start > $O/off.log 2>&1
[ ! -f /var/run/wsbsd_nomac.pid ] || { echo "FAIL: started with wsbsd_nomac_enable unset"; rcrun onestop; exit 1; }
# 2. start: our launchd answers its bootstrap port
t0=$(ms); rcrun onestart > $O/start.log 2>&1 || { echo "FAIL: start"; cat $O/start.log; exit 1; }
n=0; while :; do chroot $R /usr/libexec/pearos/lookuptest com.pearos.none > $O/lookup.log 2>&1; grep -q "bootstrap_look_up: kr" $O/lookup.log && break; n=$((n + 1)); [ $n -gt 50 ] && break; sleep 0.1; done
t1=$(ms); echo "rc start -> launchd answers: $((t1 - t0)) ms" | tee $O/times.txt
grep -q "bootstrap_look_up: kr" $O/lookup.log || { echo "FAIL: launchd does not answer"; cat $O/start.log /var/log/wsbsd_nomac.log; rcrun onestop; exit 1; }
rcrun onestatus | tee $O/status.log | grep -q running || { echo "FAIL: status"; rcrun onestop; exit 1; }
# 3. a daemon that launchd starts on demand, through the same wire as m2.sh
chroot $R /usr/libexec/pearos/odtest > $O/odtest.log 2>&1; ost=$?
t2=$(ms); echo "odtest (on-demand start of opendirectoryd): $((t2 - t1)) ms" | tee -a $O/times.txt
ps ax -o pid,command | grep "pearos/opendirectoryd" | grep -v grep > $O/ps.txt
# 4. stop puts everything back
rcrun onestop; sleep 1
c1=$(sysctl -n kern.darwinator.use_cache); d1=$(sysctl -n kern.darwinator.dyld)
[ $ost = 0 ] || { echo "FAIL: odtest status $ost"; exit 1; }
grep -q "^getpwuid: rc 0 version=2 pw_name=root" $O/odtest.log || { echo "FAIL: odtest getpwuid"; exit 1; }
[ -s $O/ps.txt ] || { echo "FAIL: launchd did not start opendirectoryd"; exit 1; }
[ "$c0 $d0" = "$c1 $d1" ] || { echo "FAIL: sysctls not restored ($c0 $d0 -> $c1 $d1)"; exit 1; }
mount | grep -q " $R/dev " && { echo "FAIL: devfs of the root still mounted"; exit 1; }
pgrep -f "$R/usr/libexec/pearos/launchd|pearos/launchd" >/dev/null && { echo "FAIL: launchd still running"; exit 1; }
[ ! -e $R/System ] || { echo "FAIL: $R/System exists"; exit 1; }
echo "OK: rc script wsbsd_nomac: off by default; start -> launchd up; opendirectoryd answered on demand; stop restored sysctls and devfs; no /System in the root"

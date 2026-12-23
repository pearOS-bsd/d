#!/bin/sh
# Regression test: an XPC service with _MultipleInstances gets one process per xpc_connection_create (look-up 0x324), a service without gets one.
# Runs as root on the lab VM (kern.darwinator.dyld=1) with the binaries of d/darwin: launchd, svc-stub (D, default /root/cur/dout) and xpcmulti (this directory).
#   sh multi-instance.sh [LAUNCHD] [XPCMULTI]       Exit status 0 = every check passed.
L=${1:-./launchd}; X=${2:-./xpcmulti}; D=${D:-/root/cur/dout}; HERE=$(cd "$(dirname "$0")" && pwd); fail=0
pkill -9 -f "svc-stub com.pearos.test" 2>/dev/null; sleep 1
count() { pgrep -f "svc-stub $1\$" | wc -l | tr -d ' '; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fail=1; fi; }
sed "s#/root/cur/dout#$D#" $HERE/com.pearos.test.multi.plist > /tmp/com.pearos.test.multi.plist
sed -e 's#com.pearos.test.multi#com.pearos.test.single#g' -e '/_MultipleInstances/,+1d' /tmp/com.pearos.test.multi.plist > /tmp/com.pearos.test.single.plist
(cd /tmp; nohup $L /tmp/com.pearos.test.multi.plist /tmp/com.pearos.test.single.plist >/tmp/multi-ld.log 2>&1 & echo $! >/tmp/multi-ld.pid)
sleep 2
$X com.pearos.test.multi 3 3 >/dev/null 2>&1
check "multiple instances: 3 connections, 3 processes" "$(count com.pearos.test.multi)" 3
check "multiple instances: each instance checked in" "$(grep -c 'check-in of the instance' /tmp/multi-ld.log)" 3
pkill -9 -f "svc-stub com.pearos.test.multi"; sleep 1
$X com.pearos.test.multi 3 4 kill >/dev/null 2>&1 &
sleep 2.5
check "xpc_connection_kill: the instance of that connection got the signal" "$(grep -c 'kill of the instance of com.pearos.test.multi' /tmp/multi-ld.log)" 1
check "xpc_connection_kill: the other 2 instances still run" "$(count com.pearos.test.multi)" 2
wait
$X com.pearos.test.single 3 3 >/dev/null 2>&1
check "single instance: 3 connections, 1 process" "$(count com.pearos.test.single)" 1
pkill -9 -f "svc-stub com.pearos.test"; sleep 1
check "instances reaped: slots free" "$(grep -c 'instance of com.pearos.test.multi (pid.*exited' /tmp/multi-ld.log)" 6
kill -9 $(cat /tmp/multi-ld.pid) 2>/dev/null; rm -f /tmp/multi-ld.pid /tmp/com.pearos.test.*.plist
exit $fail

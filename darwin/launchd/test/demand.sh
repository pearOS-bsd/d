#!/bin/sh
# A killed job comes back at the next message, on the same port (as the Mac's launchd).  test/demand.c is the job and the client.
#   pearOS (root, a darwinator with MACH_NOTIFY_PORT_DESTROYED):  sh demand.sh DIR    DIR holds launchd bsexec demand (make launchd bsexec demand)
#   a Mac (any user with a session):                              sh demand.sh DIR mac   DIR holds demand (clang demand.c -o demand)
# Exit status 0 = every check passed.  Only processes that this script started are killed.
D=${1:-.}; D=$(cd "$D" && pwd); W=${W:-/tmp/demandtest.$$}; fail=0
S=com.pearos.test.demand
mkdir -p $W
job() {	# job FILE LABEL EXTRA-KEYS [ARG]
	cat > $1 <<P
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>Label</key><string>$2</string>
<key>MachServices</key><dict><key>$2</key><true/></dict>
<key>ThrottleInterval</key><integer>1</integer>$3
<key>ProgramArguments</key><array><string>$D/demand</string><string>server</string><string>$2</string></array></dict></plist>
P
}
job $W/a.plist $S.a ""
job $W/b.plist $S.b "<key>KeepAlive</key><true/>"
job $W/c.plist $S.c ""
sed "s|<key>$S.c</key><true/>|<key>$S.c</key><dict><key>ResetAtClose</key><true/></dict>|" $W/c.plist > $W/c.tmp && mv $W/c.tmp $W/c.plist
if [ "$2" = mac ]; then
	U=gui/$(id -u)
	for n in a b c; do launchctl bootstrap $U $W/$n.plist || exit 1; done
	run() { "$D/demand" "$@"; }
else
	daemon -f -p $W/launchd.pid -o $W/launchd.log $D/launchd -D $W/state $W/a.plist $W/b.plist $W/c.plist
	i=0; while [ $i -lt 40 ] && ! grep -q "serving the bootstrap" $W/launchd.log 2>/dev/null; do sleep 0.25; i=$((i + 1)); done
	run() { $D/bsexec -p $(cat $W/launchd.pid) $D/demand "$@"; }
fi
for t in "client $S.a" "queued $S.a" "client $S.b" "queued $S.b"; do
	if out=$(run $t 2>&1); then echo "ok   $t"; else echo "FAIL $t"; fail=1; fi
	echo "$out" | sed 's/^/     | /'
	sleep 2
done
# ResetAtClose: the port dies with the job, the client sees a dead name
out=$(run client $S.c 2>&1)
if echo "$out" | grep -q "dead name 1"; then echo "ok   ResetAtClose: dead name"; else echo "FAIL ResetAtClose"; fail=1; fi
echo "$out" | sed 's/^/     | /'
if [ "$2" = mac ]; then
	for n in a b c; do launchctl bootout $U/$S.$n; done
else
	kill $(cat $W/launchd.pid)
	sed 's/^/     launchd | /' $W/launchd.log | tail -30
fi
exit $fail

#!/bin/sh
# Bootstrap domains: several launchds at the same time, each with its own tree of domains, and the domains inside one launchd.
# Runs as root on a pearOS / FreeBSD system whose darwinator has the bootstrap domains (kern.darwinator.bootstrap_domains) and kern.darwinator.dyld=1.
#   sh domains.sh [DIR]     DIR holds launchd lookuptest bsexec domjob (make all in darwin/launchd), default .   Exit status 0 = every check passed.
# Nothing is killed but the processes this script started (by pid).  A launchd that is already running (the system's) is not touched: the launchds of the test are private ones.
# The tests use "nobody" (uid 65534) as the user whose domains are made.
D=${1:-.}; D=$(cd "$D" && pwd); W=${W:-/tmp/domtest.$$}; fail=0; PIDS=""
L=$D/launchd; T=$D/lookuptest; X=$D/bsexec; J=$D/domjob; U=65534
mkdir -p $W && chmod 1777 $W
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', want '$3'"; fail=1; fi; }
has() { case "$3" in *"$2"*) echo "ok   $1" ;; *) echo "FAIL $1: '$3' does not contain '$2'"; fail=1 ;; esac; }
kr() { sed -n 's/.*kr \([0-9a-f]*\).*/\1/p' | head -1; }
plist() {	# plist FILE LABEL SERVICE OUTFILE: an on-demand job (domjob checks the service in and writes OUTFILE)
	cat > $1 <<P
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>Label</key><string>$2</string>
<key>MachServices</key><dict><key>$3</key><true/></dict>
<key>ProgramArguments</key><array><string>$J</string><string>$3</string><string>$4</string></array></dict></plist>
P
}
# startld NAME [ARGS...]: a launchd with its own state directory; its pid in $W/NAME.pid
startld() {
	n=$1; shift
	daemon -f -p $W/$n.pid -o $W/$n.log $L -D $W/state.$n "$@"
	i=0; while [ $i -lt 40 ] && ! grep -q "serving the bootstrap" $W/$n.log 2>/dev/null; do sleep 0.25; i=$((i + 1)); done
	PIDS="$PIDS $(cat $W/$n.pid)"
}
dom() { sysctl -n kern.darwinator.bootstrap_domains; }
sysp() { sysctl -n kern.darwinator.bootstrap_system_pid; }
if ! sysctl -n kern.darwinator.bootstrap_domains >/dev/null 2>&1; then echo "SKIP: this darwinator has no bootstrap domains"; exit 0; fi

D0=$(dom); S0=$(sysp)
plist $W/a.plist com.pearos.dt.a com.pearos.dt.a.svc $W/a.job
plist $W/b.plist com.pearos.dt.b com.pearos.dt.b.svc $W/b.job
plist $W/c.plist com.pearos.dt.c com.pearos.dt.c.svc $W/c.job
startld a $W/a.plist
startld b $W/b.plist
chown nobody $W; chmod 1777 $W; chmod 755 $W/*.plist
daemon -f -p $W/c.pid -o $W/c.log chroot -u nobody -g nobody / $L -D $W/state.c $W/c.plist
i=0; while [ $i -lt 40 ] && ! grep -q "serving the bootstrap" $W/c.log 2>/dev/null; do sleep 0.25; i=$((i + 1)); done
PIDS="$PIDS $(cat $W/c.pid)"
A=$(cat $W/a.pid); B=$(cat $W/b.pid); C=$(cat $W/c.pid)
check "three launchds serve a bootstrap port at the same time (one of them started by an unprivileged user)" "$(($(dom) - D0))" 3
if [ "$S0" = 0 ]; then check "the first launchd of uid 0 is the system's" "$(sysp)" "$A"; else check "the system's launchd is still the same" "$(sysp)" "$S0"; fi

# each launchd serves its own jobs: a look-up in its tree starts the job, which checks in with that launchd
for n in a b c; do
	eval p=\$$(echo $n | tr abc ABC)
	if [ $n = c ]; then out=$($X -p $p chroot -u nobody -g nobody / $T com.pearos.dt.$n.svc 2>&1); else out=$($X -p $p $T com.pearos.dt.$n.svc 2>&1); fi
	check "look-up in the tree of launchd $n finds its own job" "$(echo "$out" | kr)" 00000000
	sleep 1
	has "the job of launchd $n checked in with launchd $n" "check-in kr 00000000" "$(cat $W/$n.job 2>&1)"
done
check "the job of the unprivileged launchd runs as nobody" "$(sed -n 's/.* uid \([0-9]*\) .*/\1/p' $W/c.job)" $U
check "a look-up of the job of b in the tree of a finds nothing" "$($X -p $A $T com.pearos.dt.b.svc 2>&1 | kr)" 0000044e
has "(its answer is BOOTSTRAP_UNKNOWN_SERVICE, 1102 = 0x44e)" "kr 0000044e" "$($X -p $A $T com.pearos.dt.b.svc 2>&1)"
check "a look-up of the job of a in the tree of b finds nothing" "$($X -p $B $T com.pearos.dt.a.svc 2>&1 | kr)" 0000044e
# children inherit the bootstrap port of their parent, through a shell too (a program that is not a Mach-O file in between)
check "a Mach-O program started by sh started by a program of the tree of b is in the tree of b" "$($X -p $B sh -c "$T com.pearos.dt.b.svc" 2>&1 | kr)" 00000000
check "... and not in the tree of a" "$($X -p $B sh -c "$T com.pearos.dt.a.svc" 2>&1 | kr)" 0000044e
# the process 1 of every tree: manager pid
has "launchctl managerpid of a private tree is 1" "pid 1" "$($X -p $B $T -m 2>&1)"
has "its manager is System, uid 0" "name System uid 0" "$($X -p $B $T -m 2>&1)"

# domains inside one launchd: user/<uid> with its own services, system services visible from it, pid domains
plist $W/us.plist com.pearos.dt.us com.pearos.dt.us.svc $W/us.job
plist $W/uu.plist com.pearos.dt.uu com.pearos.dt.uu.user.svc $W/uu.job
chmod 755 $W/*.plist
startld u -s $W/us.plist -u $U $W/uu.plist
UP=$(cat $W/u.pid)
check "a plist loaded with -u UID is in user/UID (a service of the system is not loaded there)" "$($X -p $UP $T com.pearos.dt.uu.user.svc 2>&1 | kr)" 0000044e
check "the domain port of user/UID is there (bootstrap_look_up_per_user)" "$($X -p $UP $T -u $U 2>&1 | kr)" 00000000
check "a service of user/UID is found from the user's domain port" "$($X -p $UP $X -u $U $T com.pearos.dt.uu.user.svc 2>&1 | kr)" 00000000
sleep 1
check "the user's job was started by this launchd and checked in" "$(grep -c 'check-in kr 00000000' $W/uu.job)" 1
check "a service of the system is found from the user's domain (parent)" "$($X -p $UP $X -u $U $T com.pearos.dt.us.svc 2>&1 | kr)" 00000000
check "a service of the system is found from the system port" "$($X -p $UP $T com.pearos.dt.us.svc 2>&1 | kr)" 00000000
check "a request of the user on the system port is put in the user's domain" "$($X -p $UP chroot -u nobody -g nobody / $T com.pearos.dt.uu.user.svc 2>&1 | kr)" 00000000
has "manager of user/UID: Background, the uid, pid 1" "name Background uid $U pid 1" "$($X -p $UP $X -u $U $T -m 2>&1)"
has "manager of the system: System, uid 0, pid 1" "name System uid 0 pid 1" "$($X -p $UP $T -m 2>&1)"
has "a user may not ask for the domain of uid 0 (the Mac answers 144)" "kr 00000090" "$($X -p $UP chroot -u nobody -g nobody / $T -u 0 2>&1)"
has "root may ask for the domain of any user" "kr 00000000" "$($X -p $UP $T -u $U 2>&1)"
has "a name registered in the own domain (pid/<pid>) is found by the process" "look_up of it: kr 00000000" "$($X -p $UP $T -r com.pearos.dt.pidreg 2>&1)"
check "... and by no other process" "$($X -p $UP $T com.pearos.dt.pidreg 2>&1 | kr)" 0000044e

# the system's launchd (or whoever else) did not notice any of this
if [ "$S0" != 0 ]; then check "the system's launchd is still the same one after the tests" "$(sysp)" "$S0"; fi
for p in $PIDS; do kill $p 2>/dev/null; done
for f in a b c uu us; do pj=$(sed -n 's/.* pid \([0-9]*\) .*/\1/p' $W/$f.job 2>/dev/null); [ -n "$pj" ] && kill $pj 2>/dev/null; done
sleep 1
check "the launchds that the test started are gone" "$(($(dom) - D0))" 0
rm -rf $W
[ $fail = 0 ] && echo "ALL PASSED"
exit $fail

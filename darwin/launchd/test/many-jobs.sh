#!/bin/sh
# Regression test: many job plists on the command line (the image loads about 65 and grows: the old limits were 64 jobs and 99 command line items).
# Runs as root on a pearOS system (darwinator loaded, kern.darwinator.dyld=1), no desktop needed.
#   sh many-jobs.sh LAUNCHD LOOKUPTEST [N]     LAUNCHD, LOOKUPTEST: the Mach-O programs of this directory (make launchd lookuptest); N plists, default 120
# Each plist is a job test.many.<i> with the Mach service test.many.svc.<i> and the program /bin/sleep.  Passes when launchd reads all N ("job test.many.<i>" lines, no "cannot read"),
# and a look-up of the last service starts the last job.  Exit status 0 = pass.
L="$1"; LT="$2"; N="${3:-120}"; T=${TMPDIR:-/var/tmp}/many-jobs.$$
[ -x "$L" ] && [ -x "$LT" ] || { echo "usage: sh many-jobs.sh LAUNCHD LOOKUPTEST [N]"; exit 2; }
case "$L" in /*) ;; *) L="$PWD/$L" ;; esac; case "$LT" in /*) ;; *) LT="$PWD/$LT" ;; esac
mkdir -p "$T"; list=""; i=1
while [ $i -le "$N" ]; do
	cat > "$T/test.many.$i.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>Label</key><string>test.many.$i</string>
<key>MachServices</key><dict><key>test.many.svc.$i</key><true/></dict>
<key>ProgramArguments</key><array><string>/bin/sleep</string><string>$((600 + i))</string></array></dict></plist>
P
	list="$list $T/test.many.$i.plist"; i=$((i + 1))
done
pkill -x launchd 2>/dev/null; sleep 1
( cd /tmp; exec "$L" $list ) > "$T/launchd.log" 2>&1 &
LP=$!; sleep 4
"$LT" "test.many.svc.$N" > "$T/lookup.log" 2>&1; sleep 3
jobs=$(grep -c "^launchd: job test.many\." "$T/launchd.log"); bad=$(grep -c "cannot read the job" "$T/launchd.log")
started=$(pgrep -f "^/bin/sleep $((600 + N))\$" | wc -l | tr -d ' ')
kill -9 $LP 2>/dev/null; pkill -f "^/bin/sleep 6[0-9][0-9]\$" 2>/dev/null; pkill -f "^/bin/sleep 7[0-9][0-9]\$" 2>/dev/null
echo "plists $N, jobs read $jobs, cannot read $bad, last job started $started"
rm -rf "$T"
[ "$jobs" = "$N" ] && [ "$bad" = 0 ] && [ "$started" -ge 1 ]

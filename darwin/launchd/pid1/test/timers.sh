#!/bin/sh
# The timer keys, KeepAlive PathState and QueueDirectories of process 1, on FreeBSD (CI and the lab), as root: the next calendar times of a dry run, then a live run of `launchd -T` for about 90 s.
# usage: sh test/timers.sh PATH/TO/launchd
set -e
L=$(realpath "$1"); T=$(mktemp -d); Z=$(mktemp -d); trap '[ $P = 0 ] || kill $P 2>/dev/null || true; rm -rf "$T" "$Z"' EXIT
P=0
d="$T/System/Library/LaunchDaemons"; mkdir -p "$d" "$T/q"
job() { printf '<?xml version="1.0" encoding="UTF-8"?>\n<plist version="1.0"><dict><key>Label</key><string>%s</string>%s</dict></plist>\n' "$1" "$2" > "$d/$1.plist"; }
int() { printf '<key>%s</key><integer>%s</integer>' "$1" "$2"; }
bad=0
has() { grep -qF "$1" "$Z/out" || { echo "FAIL: missing: $1"; bad=1; }; }

# the next time of StartCalendarInterval, from Thursday 30 April 2026 23:58:00 UTC
cal() { job "$1" "<key>Program</key><string>/bin/true</string><key>StartCalendarInterval</key>$2"; }
cal every '<dict/>'
cal hourly "<dict>$(int Minute 30)</dict>"
cal daily "<dict>$(int Hour 3)$(int Minute 1)</dict>"
cal d31 "<dict>$(int Day 31)$(int Hour 0)$(int Minute 0)</dict>"
cal sun7 "<dict>$(int Weekday 7)$(int Hour 4)$(int Minute 15)</dict>"
cal either "<dict>$(int Day 3)$(int Weekday 6)$(int Hour 1)$(int Minute 0)</dict>"
cal monthwd "<dict>$(int Month 6)$(int Weekday 6)$(int Hour 1)$(int Minute 0)</dict>"
cal month "<dict>$(int Month 6)$(int Day 2)$(int Hour 1)$(int Minute 0)</dict>"
cal list "<array><dict>$(int Hour 5)$(int Minute 0)</dict><dict>$(int Hour 1)$(int Minute 31)</dict></array>"
cal badhour "<dict>$(int Hour 24)$(int Minute 45)</dict>"
cal hour "<dict>$(int Hour 3)</dict>"
cal wdmin "<dict>$(int Weekday 5)$(int Minute 30)</dict>"
mkdir -p "$T/System/Library/xpc"; echo "<plist><dict/></plist>" > "$T/System/Library/xpc/launchd.plist"
TZ=UTC "$L" -n -r "$T" -t 1777593480 > "$Z/out"
has 'job every: next 2026-04-30 23:59'
has 'job hourly: next 2026-05-01 00:30'
has 'job daily: next 2026-05-01 03:01'
has 'job d31: next 2026-05-01 00:00'
has 'job sun7: next 2026-05-03 04:15'
has 'job either: next 2026-05-02 01:00'
has 'job monthwd: next 2026-05-02 01:00'
has 'job month: next 2026-06-02 01:00'
has 'job list: next 2026-05-01 01:31'
has 'badhour: StartCalendarInterval: bad key Hour left out'
has 'job badhour: next 2026-05-01 00:45'
has 'job hour: next 2026-05-01 03:00'
has 'job wdmin: next 2026-05-01 00:30'

# a live run: each job writes the seconds since the start into its file
rm "$d"/*.plist
now=$(date +%s)
run() { job "$1" "<key>ProgramArguments</key><array><string>/bin/sh</string><string>-c</string><string>echo \$((\$(date +%s) - $now)) &gt;&gt; $Z/$1; $2</string></array>$3"; }
run iv "true" "$(int StartInterval 5)$(int ThrottleInterval 1)"
run over "sleep 7" "$(int StartInterval 4)$(int ThrottleInterval 1)"
run thr "true" "$(int StartInterval 2)"
run cal "true" "<key>StartCalendarInterval</key><dict/>"
run queue "rm -f $T/q/*" "<key>QueueDirectories</key><array><string>/q</string></array>$(int ThrottleInterval 1)"
run path "sleep 100" "<key>KeepAlive</key><dict><key>PathState</key><dict><key>/flag</key><true/></dict></dict>"
"$L" -T -r "$T" > "$Z/log" 2>&1 & P=$!
sleep 20
[ -e "$Z/queue" ] && { echo "FAIL: queue ran with an empty directory"; bad=1; }
[ -e "$Z/path" ] && { echo "FAIL: PathState ran without its path"; bad=1; }
touch "$T/q/x" "$T/flag"
sleep 70
kill $P
# first number of a file, and the gaps between the numbers
first() { head -1 "$Z/$1" 2>/dev/null || echo -1; }
gaps() { awk 'NR > 1 { printf "%d ", $1 - p } { p = $1 }' "$Z/$1"; }
near() { [ "$2" -ge "$3" ] && [ "$2" -le "$4" ] || { echo "FAIL: $1 = $2, wanted $3..$4"; bad=1; }; }
for f in iv over thr cal queue path; do echo "$f: $(tr '\n' ' ' < "$Z/$f" 2>/dev/null)"; done
near "first run of StartInterval 5" "$(first iv)" 4 7
for g in $(gaps iv); do near "gap of StartInterval 5" "$g" 4 7; done
for g in $(gaps over); do near "gap of a 7 s job with StartInterval 4" "$g" 10 13; done
for g in $(gaps thr); do near "gap of StartInterval 2 under the default throttle" "$g" 10 11; done
near "runs of the every-minute calendar job in 90 s" "$(grep -c . "$Z/cal")" 1 2
near "queue after the file" "$(first queue)" 20 23
near "runs of the queue job" "$(grep -c . "$Z/queue")" 1 1
near "PathState after the file" "$(first path)" 20 23
# cron as the job com.vix.cron has it (iso launchd/): not running while nobody has a crontab, started by QueueDirectories when one appears
rm "$d"/*.plist "$Z/log"
pkill -x cron 2>/dev/null || true
mkdir -p "$T/usr/lib/cron"; ln -s /var/cron/tabs "$T/usr/lib/cron/tabs"
had=$(crontab -l 2>/dev/null || true)
if [ -n "$had" ]; then echo "cron test left out: root has a crontab here"; else
	job com.vix.cron "<key>ProgramArguments</key><array><string>/usr/sbin/cron</string><string>-n</string></array><key>QueueDirectories</key><array><string>/usr/lib/cron/tabs</string></array><key>KeepAlive</key><dict><key>PathState</key><dict><key>/etc/crontab</key><true/></dict></dict>"
	"$L" -T -r "$T" > "$Z/log" 2>&1 & P=$!
	sleep 3
	pgrep -x cron >/dev/null && { echo "FAIL: cron runs with no crontab"; bad=1; }
	echo "* * * * * touch $Z/cronran" | crontab -
	sleep 4
	pgrep -x cron >/dev/null || { echo "FAIL: cron not started for a new crontab"; bad=1; }
	i=0; while [ ! -e "$Z/cronran" ] && [ $i -lt 130 ]; do sleep 1; i=$((i + 1)); done
	[ -e "$Z/cronran" ] || { echo "FAIL: the crontab line did not run"; bad=1; }
	crontab -r; kill $P; P=0; pkill -x cron || true
fi
[ $bad = 0 ] && echo "timers: ok" || { cat "$Z/out" "$Z/log"; exit 1; }

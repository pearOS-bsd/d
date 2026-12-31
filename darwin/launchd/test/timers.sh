#!/bin/sh
# The timer keys of the Mach launchd and the LaunchAgents folders, on pearOS (root): sh test/timers.sh DIR   (DIR has the built launchd).  A second launchd,
# a private tree of bootstrap domains, about 70 s.
set -e
B=$(realpath "$1"); W=$(mktemp -d /tmp/timers.XXXXXX); chmod 755 $W; mkdir -m 777 $W/out; mkdir $W/agents; P=0
trap '[ $P = 0 ] || kill $P 2>/dev/null || true; rm -rf $W' EXIT
U=$(id -u nobody)
job() { printf '<?xml version="1.0" encoding="UTF-8"?>\n<plist version="1.0"><dict><key>Label</key><string>com.pearos.test.%s</string><key>ProgramArguments</key><array><string>/bin/sh</string><string>-c</string><string>echo $(date +%%s) $(id -un) &gt;&gt; '"$W/out/%s"'; %s</string></array>%s</dict></plist>\n' "$2" "$2" "$3" "$4" > "$1/$2.plist"; }
int() { printf '<key>%s</key><integer>%s</integer>' "$1" "$2"; }
job $W iv true "$(int StartInterval 5)$(int ThrottleInterval 1)"
job $W over "sleep 7" "$(int StartInterval 4)$(int ThrottleInterval 1)"
job $W cal true "<key>StartCalendarInterval</key><array><dict/></array>"
job $W never true "<key>StartCalendarInterval</key><dict>$(int Month 1)$(int Day 1)$(int Hour 0)$(int Minute 0)</dict>"
job $W off true "<key>Disabled</key><true/>$(int StartInterval 2)"
# an agent: runs as the user of the domain whatever UserName says; its log is opened by that user
job $W/agents agent true "<key>UserName</key><string>root</string><key>RunAtLoad</key><true/>$(int StartInterval 5)$(int ThrottleInterval 1)<key>StandardErrorPath</key><string>$W/out/err</string>"
job $W/agents env 'echo $HOME $USER $LOGNAME &gt; '"$W"'/out/env' "<key>RunAtLoad</key><true/>"
now=$(date +%s)
$B/launchd -D $W/state $W/iv.plist $W/over.plist $W/cal.plist $W/never.plist $W/off.plist -g $U $W/agents > $W/log 2>&1 & P=$!
sleep 68
kill $P; P=0
bad=0
first() { [ -s $W/out/$1 ] && echo $(($(head -1 $W/out/$1 | cut -d' ' -f1) - now)) || echo -1; }
gaps() { awk 'NR > 1 { printf "%d ", $1 - p } { p = $1 }' $W/out/$1; }
near() { [ "$2" -ge "$3" ] && [ "$2" -le "$4" ] || { echo "FAIL: $1 = $2, wanted $3..$4"; bad=1; }; }
for f in iv over cal agent; do echo "$f: first $(first $f), gaps $(gaps $f)"; done
near "first run of StartInterval 5" "$(first iv)" 4 7
for g in $(gaps iv); do near "gap of StartInterval 5" $g 4 7; done
for g in $(gaps over); do near "gap of a 7 s job with StartInterval 4" $g 10 13; done
near "runs of the every-minute calendar job" "$(grep -c . $W/out/cal)" 1 2
[ ! -e $W/out/never ] || { echo "FAIL: the job of 1 January ran"; bad=1; }
[ ! -e $W/out/off ] || { echo "FAIL: a disabled job ran"; bad=1; }
[ "$(cat $W/out/env)" = "$(pw usershow nobody | cut -d: -f9) nobody nobody" ] || { echo "FAIL: the agent's HOME, USER, LOGNAME: $(cat $W/out/env)"; bad=1; }
near "first run of the agent (RunAtLoad)" "$(first agent)" 0 2
[ "$(cut -d' ' -f2 $W/out/agent | sort -u)" = nobody ] || { echo "FAIL: the agent did not run as nobody"; bad=1; }
[ "$(stat -f %Su $W/out/err)" = nobody ] || { echo "FAIL: the agent's log was not opened as its user"; bad=1; }
[ $bad = 0 ] && echo "timers: ok" || { cat $W/log; exit 1; }

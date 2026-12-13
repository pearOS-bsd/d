#!/bin/sh
# The end-to-end test on a pearOS / darwinator system (FreeBSD, root): launchd of pearOS starts coreaudiod and the test client sine, which plays a tone through the real CoreAudio client.
#   sh run.sh BINDIR LAUNCHD [SECONDS] [INSERT]
# TONES="440 660": one client per tone, at the same time (the daemon mixes them).
# BINDIR: coreaudiod, sine (and the two test dylibs) built by ../build.sh and build.sh; LAUNCHD: the launchd of darwin/launchd.  The dyld shared cache of a Mac must be in place (macdeps).
# INSERT: a dylib for DYLD_INSERT_LIBRARIES of sine (semaphores.dylib: the other IO path; oslogtrace.dylib: what the client logs).
# COREAUDIOD_DSP=FILE in the environment: the sound goes to a file (a machine with no sound card).  In a VM with a sound card, record the card (qemu -audiodev wav) and check with checkwav.py.
set -u
BIN="$(cd "${1:?binaries}" && pwd)"; LAUNCHD="${2:?launchd}"; SECS="${3:-3}"; INSERT="${4:-}"
R="${RUNDIR:-/var/tmp/coreaudiod-test}"
kldstat -q -n darwinator.ko || { echo "darwinator is not loaded"; exit 1; }
pkill -9 -f "$R/" 2>/dev/null; sleep 0.3
mkdir -p "$R"; rm -f "$R"/*
cp "$BIN/coreaudiod" "$BIN/sine" "$R/"; cp "$BIN"/*.dylib "$R/" 2>/dev/null; cp "$LAUNCHD" "$R/launchd"
sed -e "s|/usr/sbin/coreaudiod|$R/coreaudiod|" -e "/<key>UserName<\/key>/{N;d;}" -e "s|<key>MachServices</key>|<key>EnvironmentVariables</key><dict><key>COREAUDIOD_TRACE</key><string>1</string><key>COREAUDIOD_DSP</key><string>${COREAUDIOD_DSP:-/dev/dsp}</string></dict>&|" "$(dirname "$0")/../launchd/com.apple.audio.coreaudiod.plist" > "$R/coreaudiod.plist" 2>/dev/null ||
	{ echo "the job's property list is missing (../launchd/)"; exit 1; }
cd "$R" || exit 1
# a launchd that is not the first one of the machine serves only its own programs, and the check-in of a job needs it to be the system's: run this with no other launchd of pearOS up
set --
n=0
for hz in ${TONES:-440}; do set -- "$@" "/usr/bin/env DYLD_INSERT_LIBRARIES=$INSERT $R/sine $SECS $hz"; n=$((n + 1)); done
HOME="$R" nohup "$R/launchd" "$R/coreaudiod.plist" "$@" >"$R/run.log" 2>&1 &
i=0; while [ $i -lt $((SECS + 20)) ]; do [ "$(grep -c '^stop: ' "$R/run.log" 2>/dev/null)" -ge $n ] && break; sleep 1; i=$((i + 1)); done
sleep 1
pkill -9 -f "$R/"
grep -vE '^launchd:|NOT FOUND' "$R/run.log"
grep -q '^before: device .*: 0, 1 output streams' "$R/run.log" && [ "$(grep -c '^start: 0' "$R/run.log")" = $n ] && [ "$(grep -c '^stop: 0' "$R/run.log")" = $n ]

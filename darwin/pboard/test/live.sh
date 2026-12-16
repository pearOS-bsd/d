#!/bin/sh
# Live A/B on a pearOS system with the Mac side running (launchd with the job com.apple.pboard loaded: Apple's program or ours, see ../launchd).
#   sh live.sh PBCLIENT USER > transcript-apple.txt     then restart the stack with the other job and run again > transcript-ours.txt; diff the two.
# Two separate processes: one copies, the other pastes (the daemon is the only thing they share).  Needs root on the VM.
C="${1:?path of pbclient}"; U="${2:-alex}"
run() { echo "## $*"; su "$U" -c "$C $*" 2>&1; }
run get                      # empty clipboard at start (or what is left)
run set "hello pearOS"
run get                      # a second process sees the text
run set "second"
run get
run watch 2 &                # a third process watches while a fourth changes the clipboard
sleep 1; run set "third" >/dev/null; wait
run get

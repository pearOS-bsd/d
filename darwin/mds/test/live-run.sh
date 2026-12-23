#!/bin/sh
# Live index test on the lab VM: files are created / renamed / removed with the fsfeed stand-in (a real file operation plus the record the kernel would write),
# our fseventsd turns the records into Apple's FSEvents stream, mds (Apple's FSEvents client) updates the index, Apple's mdfind sees it.
#   [REAL=1] sh live-run.sh OUTDIR   (REAL=1: no stand-in, the daemon reads the real /dev/fsevents of darwinator feat/fsevents-kernel and the operations are done by fsfeed on /dev/null: a Mach-O process, so that darwinator sees them; FreeBSD tools are not hooked) (OUTDIR: built mds, fseventsd, fsfeed, mdfind in $MDFIND)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/../out}"; FD="${FSD_OUT:?FSD_OUT=directory with the built fseventsd and fsfeed}"; F="${MDFIND:?MDFIND=the Apple mdfind (thin slice)}"
SSH="${SSH:-ssh -p 2222 -i $HOME/fbsd-vm/id_ed25519 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null root@localhost}"
$SSH 'mkdir -p /root/mds/fsd /root/mds/jobs; pkill -x mds; pkill -x fseventsd; pkill -f "launchd /root/mds/jobs"; sleep 2; rm -f /root/mds/fsd/feed /root/mds/fsd/use-feed; mkfifo /root/mds/fsd/feed; [ -z "'$REAL'" ] && touch /root/mds/fsd/use-feed; sh /root/mds/q/tree.sh /root/mds/vol >/dev/null' || true
for f in "$O/mds"; do $SSH "cat > /root/mds/$(basename $f)" < "$f"; done
for f in "$FD/fseventsd" "$FD/fsfeed"; do $SSH "cat > /root/mds/fsd/$(basename $f)" < "$f"; done
$SSH 'cat > /root/mds/live.sh' < "$H/live.sh"; $SSH 'cat > /root/mds/jobs/live.plist' < "$H/live-job.plist"
$SSH 'cd /root/mds && chmod +x mds live.sh fsd/fseventsd fsd/fsfeed; for try in 1 2 3; do : > m.log; daemon -f -o /root/mds/ld.log /root/cur/dout/launchd/launchd /root/mds/jobs/live.plist; sleep 6; grep -q serving m.log && break; pkill -x mds; pkill -x fseventsd; pkill -f "launchd /root/mds/jobs"; sleep 3; done; grep -E "serving|watching|FSEvents" m.log | head'
$SSH 'cd /root/mds; REAL='"'$REAL'"'; op() { if [ -n "$REAL" ]; then fsd/fsfeed /dev/null "$@"; else fsd/fsfeed fsd/feed "$@"; fi; }; q() { echo "== $1"; timeout 15 ./mdfind -onlyin /root/mds/vol "kMDItemFSName == \"$1\""; }
 q fresh.txt; op create /root/mds/vol/a/fresh.txt; sleep 2; q fresh.txt
 q moved.txt; op mv /root/mds/vol/a/fresh.txt /root/mds/vol/b/moved.txt; sleep 2; q fresh.txt; q moved.txt
 op mkdir /root/mds/vol/a/newdir; op create /root/mds/vol/a/newdir/inner.txt; sleep 2; q inner.txt
 op rm /root/mds/vol/b/moved.txt; sleep 2; q moved.txt; echo "== count of folder newdir"; timeout 15 ./mdfind -onlyin /root/mds/vol/a/newdir -count "kMDItemFSName == \"*.txt\""' > "${OUT:-/tmp/mds-live.txt}" 2>&1
$SSH 'grep -E "fsevents:" /root/mds/m.log | head -5; pkill -x mds; pkill -x fseventsd; pkill -f "launchd /root/mds/jobs"; true' >> "${OUT:-/tmp/mds-live.txt}" 2>&1 || true
echo "output in ${OUT:-/tmp/mds-live.txt}"

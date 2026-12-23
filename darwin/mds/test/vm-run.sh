#!/bin/sh
# Differential test on the FreeBSD lab VM (darwinator with the Mac cache): Apple's real Metadata.framework against OUR mds.
#   MDCFG=path-of-the-Mach-O-mdcfg [MDUTIL=thin x86_64 slice of /usr/bin/mdutil MDFIND=... of mdfind, Apple's, copied from the Mac for the test only] sh vm-run.sh [OUTDIR]     (mdcfg is built on a Mac: cc -o mdcfg mdcfg.c -framework CoreFoundation; OUTDIR holds the built mds)
# Everything lives in /root/mds on the VM; a private launchd (the lab's /root/cur/dout/launchd/launchd) serves com.apple.metadata.mds from our daemon.
# The volumes are test directories (MDS_VOLUMES), so nothing outside /root/mds is written.  Output: $OUT (default /tmp/mds-pearos.txt).
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/../out}"; P="${MDCFG:?MDCFG=path of the Mach-O mdcfg}"
SSH="${SSH:-ssh -p 2222 -i $HOME/fbsd-vm/id_ed25519 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null root@localhost}"
$SSH 'mkdir -p /root/mds/jobs /root/mds/vol/a /root/mds/vol/b; pkill -x mds; pkill -f "launchd /root/mds/jobs"; sleep 2; rm -rf /root/mds/vol/a/.Spotlight-V100 /root/mds/vol/b/.Spotlight-V100' || true
for f in "$O/mds" "$P" ${MDUTIL:+"$MDUTIL"} ${MDFIND:+"$MDFIND"}; do $SSH "cat > /root/mds/$(basename $f)" < "$f"; done
$SSH 'cat > /root/mds/jobs/m.plist' < "$H/vm-job.plist"
$SSH 'cd /root/mds && chmod +x mds mdcfg mdutil mdfind 2>/dev/null; true
for try in 1 2 3; do : > m.log; daemon -f -o /root/mds/ld.log /root/cur/dout/launchd/launchd /root/mds/jobs/m.plist; sleep 4; grep -q serving m.log && break; pkill -x mds; pkill -f "launchd /root/mds/jobs"; sleep 3; done; head -2 m.log'
$SSH 'cd /root/mds && for a in "attrs /root/mds/vol/a" "paths" "attrs /root/mds/vol/b/" "attrs /nonexistent"; do echo "--- mdcfg $a"; timeout 20 ./mdcfg $a 2>&1; echo "rc=$?"; done; echo "--- mdutil -a -s"; timeout 20 ./mdutil -a -s 2>&1; echo "rc=$?"; echo "--- mdfind (the query stream is not implemented: no results)"; timeout 20 ./mdfind -onlyin /root/mds/vol/a "kMDItemFSName == \"x\"" 2>&1; echo "rc=$?"; head -30 vol/a/.Spotlight-V100/VolumeConfiguration.plist' > "${OUT:-/tmp/mds-pearos.txt}"
$SSH 'pkill -x mds; pkill -f "launchd /root/mds/jobs"; true' || true
echo "output in ${OUT:-/tmp/mds-pearos.txt}"

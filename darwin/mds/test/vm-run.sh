#!/bin/sh
# Differential test on the FreeBSD lab VM (darwinator with the Mac cache): Apple's real Metadata.framework against OUR mds.
#   MDCFG=path-of-the-Mach-O-mdcfg [MDUTIL=thin x86_64 slice of /usr/bin/mdutil MDFIND=... of mdfind (needed for the queries), Apple's, copied from the Mac for the test only] sh vm-run.sh [OUTDIR]     (mdcfg is built on a Mac: cc -o mdcfg mdcfg.c -framework CoreFoundation; OUTDIR holds the built mds)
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
$SSH 'cd /root/mds && for a in "attrs /root/mds/vol/a" "paths" "attrs /root/mds/vol/b/" "attrs /nonexistent"; do echo "--- mdcfg $a"; timeout 20 ./mdcfg $a 2>&1; echo "rc=$?"; done; echo "--- mdutil -a -s"; timeout 20 ./mdutil -a -s 2>&1; echo "rc=$?";  head -30 vol/a/.Spotlight-V100/VolumeConfiguration.plist' > "${OUT:-/tmp/mds-pearos.txt}"
$SSH 'mkdir -p /root/mds/q' ; tar cf - -C "$H" tree.sh queries.sh | $SSH 'cd /root/mds/q && tar xf - && sh tree.sh /root/mds/vol >/dev/null'
# the tree was rebuilt under the volumes: restart so that the index sees it, then the 16 queries against the Mac's expected output
$SSH 'pkill -x mds; pkill -f "launchd /root/mds/jobs"; sleep 2; cd /root/mds; for try in 1 2 3; do : > m.log; daemon -f -o /root/mds/ld.log /root/cur/dout/launchd/launchd /root/mds/jobs/m.plist; sleep 4; grep -q serving m.log && break; pkill -x mds; pkill -f "launchd /root/mds/jobs"; sleep 3; done'
$SSH 'cd /root/mds/q && QRETRY=3 sh queries.sh /root/mds/vol /root/mds/mdfind' > "${QOUT:-/tmp/mds-pearos-queries.txt}" 2>&1 || true
$SSH 'pkill -x mds; pkill -f "launchd /root/mds/jobs"; true' || true
grep -v UserQueryParser "$H/expected-queries-apple.txt" > /tmp/q-apple.$$; grep -v UserQueryParser "${QOUT:-/tmp/mds-pearos-queries.txt}" > /tmp/q-ours.$$; if diff /tmp/q-apple.$$ /tmp/q-ours.$$ > /dev/null; then echo "queries: identical to the Mac"; else echo "queries: DIFFERENT"; diff /tmp/q-apple.$$ /tmp/q-ours.$$ | head -20; fi; rm -f /tmp/q-apple.$$ /tmp/q-ours.$$
echo "output in ${OUT:-/tmp/mds-pearos.txt}"

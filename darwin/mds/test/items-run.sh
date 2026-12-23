#!/bin/sh
# Differential test of FetchItems / FetchAttributeNames / FetchAttributes on the lab VM: Apple's mdls (thin slice, copied from the Mac for the test only) against OUR mds, on the tree of items-tree.sh.
#   MDLS=path-of-mdls OUT=file sh items-run.sh [OUTDIR]     (OUTDIR holds the built mds; the Mac's answer is expected-items-apple.txt, made on the Mac with: sh items-tree.sh DIR; sh items.sh DIR /usr/bin/mdls)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/../out}"; P="${MDLS:?MDLS=path of the thin x86_64 mdls}"
SSH="${SSH:-ssh -p 2222 -i $HOME/fbsd-vm/id_ed25519 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@localhost}"
$SSH 'mkdir -p /root/mds/jobs /root/mds/q; pkill -x mds; pkill -f "launchd /root/mds/jobs"; sleep 2' || true
$SSH 'cat > /root/mds/mds' < "$O/mds"; $SSH 'cat > /root/mds/mdls' < "$P"; $SSH 'cat > /root/mds/jobs/m.plist' < "$H/items-job.plist"
tar cf - -C "$H" items-tree.sh items.sh | $SSH 'cd /root/mds/q && tar xf - && chmod +x /root/mds/mds /root/mds/mdls && sh items-tree.sh /root/mds/ivol/items'
$SSH 'cd /root/mds; for try in 1 2 3 4 5 6; do : > m.log; daemon -f -o /root/mds/ld.log /root/cur/dout/launchd/launchd /root/mds/jobs/m.plist; sleep 4; grep -q serving m.log && break; pkill -x mds; pkill -f "launchd /root/mds/jobs"; sleep 3; done; head -2 m.log'
$SSH 'cd /root/mds/q && QRETRY=3 sh items.sh /root/mds/ivol/items /root/mds/mdls' > "${OUT:-/tmp/mds-items-pearos.txt}" 2>&1 || true
$SSH 'pkill -x mds; pkill -f "launchd /root/mds/jobs"; true' || true
if diff "$H/expected-items-apple.txt" "${OUT:-/tmp/mds-items-pearos.txt}" > /dev/null; then echo "items: identical to the Mac"; else echo "items: DIFFERENT"; diff "$H/expected-items-apple.txt" "${OUT:-/tmp/mds-items-pearos.txt}" | head -${DIFFN:-40}; fi

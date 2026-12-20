#!/bin/sh
# Differential test on the FreeBSD lab VM (darwinator with the Mac cache) with Apple's real FSEvents client.
#   sh vm-run.sh [OUT]    OUT = directory with the built fseventsd and fsfeed (default ../out); needs fsprobe (built on a Mac: cc -o fsprobe fsprobe.c -framework CoreServices -framework CoreFoundation) in $FSPROBE
# Default: the real /dev/fsevents of darwinator (branch feat/fsevents-kernel loaded).  FEED=1 uses the fsfeed stand-in and a FIFO instead.
# Everything lives in /root/fsd on the VM; nothing is installed.  A private launchd (the lab's /root/cur/dout/launchd/launchd) serves com.apple.FSEvents from our daemon, fed from a FIFO by fsfeed
# (the stand-in for the kernel until darwinator's /dev/fsevents emits events).  On a Mac the same scenarios.sh runs against Apple's daemon; the two outputs are diffed.
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/../out}"; P="${FSPROBE:?FSPROBE=path of the Mach-O fsprobe}"
SSH="${SSH:-ssh -p 2222 -i $HOME/fbsd-vm/id_ed25519 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null root@localhost}"
$SSH 'mkdir -p /root/fsd/jobs /root/fsd/t; pkill -x fseventsd; pkill -f "launchd /root/fsd/jobs"; sleep 3; rm -rf /System/Volumes/Data/.fseventsd; [ -p /root/fsd/feed ] || mkfifo /root/fsd/feed' || true
for f in "$O/fseventsd" "$O/fsfeed" "$P" "$H/scenarios.sh"; do $SSH "cat > /root/fsd/$(basename $f)" < "$f"; done
FEEDKEY=""; [ -n "$FEED" ] && FEEDKEY='<key>FSEVENTSD_FEED</key><string>/root/fsd/feed</string>'
$SSH "FEEDKEY='$FEEDKEY'; export FEEDKEY; "'cd /root/fsd && chmod +x fseventsd fsfeed fsprobe && cat > jobs/f.plist <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>Label</key><string>com.pearos.t.fseventsd</string><key>RunAtLoad</key><true/>
<key>MachServices</key><dict><key>com.apple.FSEvents</key><true/></dict>
<key>ProgramArguments</key><array><string>/root/fsd/fseventsd</string></array>
<key>EnvironmentVariables</key><dict>${FEEDKEY}<key>FSEVENTSD_LOG</key><string>1</string></dict>
<key>StandardErrorPath</key><string>/root/fsd/f.log</string>
</dict></plist>
EOF
for try in 1 2 3; do : > f.log; daemon -f -o /root/fsd/ld.log /root/cur/dout/launchd/launchd /root/fsd/jobs/f.plist; sleep 4; grep -q serving f.log && break; pkill -x fseventsd; pkill -f "launchd /root/fsd/jobs"; sleep 3; done; head -2 f.log'
$SSH "FEEDENV='$([ -n "$FEED" ] && echo FSPROBE_FEED=/root/fsd/feed FSPROBE_FEEDTOOL=/root/fsd/fsfeed)'"'; cd /root/fsd && export FSPROBE_SETTLE=0.5 ${FEEDENV} && for i in 1 2 3; do ./fsprobe watch /root/fsd/t 0 >/dev/null 2>&1; done; timeout 100 sh scenarios.sh /root/fsd/t' > "${OUT:-/tmp/fseventsd-pearos.txt}"
$SSH 'pkill -x fseventsd; pkill -f "launchd /root/fsd/jobs"; true' || true
echo "output in ${OUT:-/tmp/fseventsd-pearos.txt}; diff it with the same scenarios.sh run on a Mac (sudo for purge)"

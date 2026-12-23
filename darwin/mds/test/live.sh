#!/bin/sh
# the lab job of test/live-run.sh: our fseventsd (fed by a FIFO from the fsfeed stand-in for the kernel) and our mds in one launchd job tree
export MDS_LOG=1 MDS_VOLUMES=/root/mds/vol/a:/root/mds/vol/b FSEVENTSD_LOG=1
[ -f /root/mds/fsd/use-feed ] && export FSEVENTSD_FEED=/root/mds/fsd/feed	# stand-in: fsfeed writes the records; without the file the real /dev/fsevents of darwinator is read
/root/mds/fsd/fseventsd 2>/root/mds/fsd/f.log &
sleep 2
exec /root/mds/mds

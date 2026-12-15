#!/bin/sh
# compare.sh APPLE-SERVICE OUR-SERVICE: run csd-probe against Apple's coreservicesd (started with CORESERVICESD_SERVICE_NAME=APPLE-SERVICE) and ours, print the diff.
# Both daemons must already run (a private launchd with two jobs; see README).  The only expected differences are listed in README.md.
H="$(cd "$(dirname "$0")" && pwd)"; P="${PROBE:-$H/out/csd-probe}"
$P "$1" > /tmp/csd-apple.$$ 2>&1; $P "$2" > /tmp/csd-ours.$$ 2>&1
grep -q "^checkin kr" /tmp/csd-apple.$$ && grep -q "^checkin kr" /tmp/csd-ours.$$ || { echo "probe did not run"; exit 2; }
diff -u /tmp/csd-apple.$$ /tmp/csd-ours.$$ && echo "IDENTICAL"; rm -f /tmp/csd-apple.$$ /tmp/csd-ours.$$

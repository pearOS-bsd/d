#!/bin/sh
# run.sh FAKE|- [client arguments]: a private Mach launchd with notifyd, powerd and one client (CLIENT, default pstest); only these processes are killed afterwards.  BSD-2-Clause.
#   D=<directory of the daemons of d (launchd/, notifyd/)>  O=<output of ../build.sh>  WAIT=<seconds, 8>
D="${D:-/root/cur/dout}"; O="${O:-$(cd "$(dirname "$0")/.." && pwd)/out}"
[ "$1" = - ] && unset PEAR_POWERD_FAKE || export PEAR_POWERD_FAKE="$1"; shift
"$D/launchd/launchd" "$D/notifyd/notifyd" "$O/powerd" "${CLIENT:-$O/pstest} $*" & L=$!
sleep "${WAIT:-8}"
K=$(pgrep -P $L); kill -9 $L $K 2>/dev/null; wait $L 2>/dev/null; true

#!/bin/sh
# later.sh SECONDS PROGRAM [ARGS]: run a test client after a delay, with the same launchd (bootstrap) as the others
sleep "$1"; shift
d="$(dirname "$0")"; p="$1"; shift
exec "$d/$p" "$@"

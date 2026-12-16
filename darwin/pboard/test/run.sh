#!/bin/sh
# Host test of the pboard protocol core (no Mac, no VM): sh run.sh
set -e
H="$(cd "$(dirname "$0")" && pwd)"
${CC:-cc} -std=gnu11 -Wall -Wno-unused-function -I"$H" -o "${TMPDIR:-/tmp}/pbtest.$$" "$H/test_core.c" "$H/mock_xpc.c" "$H/../pbcore.c"
"${TMPDIR:-/tmp}/pbtest.$$"; rc=$?; rm -f "${TMPDIR:-/tmp}/pbtest.$$"; exit $rc

#!/bin/sh
# host test of the table parser: sh test/parse-test.sh
H="$(cd "$(dirname "$0")" && pwd)"; O="${TMPDIR:-/tmp}/emptyshell-parse.$$"
cc -O1 -w -o "$O" "$H/parse-test.c" && "$O"; r=$?; rm -f "$O"; exit $r

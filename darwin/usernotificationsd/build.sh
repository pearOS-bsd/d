#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/usernotificationsd   (FreeBSD: llvm21 for ld64.lld; elsewhere CC=clang LD64=path/to/ld64.lld)
# The store is bsd/usernoted/WSUNStore.m (Apple's db2 format), built here against compat/ (declarations only) and the system libsqlite3.
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"
EXTRA_CFLAGS="-I$H/compat" EXTRA_LIBS="sqlite3=/usr/lib/libsqlite3.dylib" sh "$H/../common/build-objc.sh" "$O/usernotificationsd" "$H/usernotificationsd.m" "$H/../../bsd/usernoted/WSUNStore.m"

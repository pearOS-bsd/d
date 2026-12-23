#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/containermanagerd   (FreeBSD: llvm21 for ld64.lld; elsewhere set LD64=path/to/ld64.lld, CC=clang)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
CC="${CC:-cc}"; LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"
F="--target=x86_64-apple-macosx12.0 -fblocks -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -Wno-unused-function"
$CC $F -c "$H/containermanagerd.c" -o "$O/containermanagerd.o"
$CC $F -c "$H/../common/mcm.c" -o "$O/mcm.o"
$CC $F -c "$H/../common/csent.c" -o "$O/csent.o"
"$LD64" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/containermanagerd" "$O/containermanagerd.o" "$O/mcm.o" "$O/csent.o" -L"$H" -lSystem

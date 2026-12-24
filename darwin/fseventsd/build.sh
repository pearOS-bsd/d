#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/fseventsd   (FreeBSD VM: clang + ld64.lld, the Mac's libSystem text stub; CI: CC=clang LD64=ld64.lld)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
CC="${CC:-cc}"; LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -Wno-unused-function -c "$H/fseventsd.c" -o "$O/fseventsd.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/fseventsd" "$O/fseventsd.o" -L"$H" -lSystem -weak-lz
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -c "$H/fsfeed.c" -o "$O/fsfeed.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/fsfeed" "$O/fsfeed.o" -L"$H" -lSystem

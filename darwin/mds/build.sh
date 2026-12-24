#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/mds   (FreeBSD VM: clang + ld64.lld, the Mac's libSystem text stub; CI: CC=clang LD64=ld64.lld)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
CC="${CC:-cc}"; LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"
$CC --target=x86_64-apple-macosx12.0 -O1 -fblocks -ffreestanding -fno-builtin -fno-stack-protector -Wall -Wno-unused-function -c "$H/mds.c" -o "$O/mds.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/mds" "$O/mds.o" -L"$H" -lSystem "$H/CoreServices.tbd" "$H/CoreFoundation.tbd"
# the importer host of mds (Apple's .mdimporter plug-ins run in it)
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -Wno-unused-function -c "$H/mdworker.c" -o "$O/mdworker.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/mdworker" "$O/mdworker.o" -L"$H" -lSystem "$H/libobjc.tbd" "$H/CoreFoundation.tbd"

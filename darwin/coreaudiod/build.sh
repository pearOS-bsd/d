#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/coreaudiod   (on the FreeBSD VM: clang and ld64.lld of llvm21)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
LD="${LD:-/usr/local/llvm21/bin/ld64.lld}"; CC="${CC:-cc}"
for f in coreaudiod objects oss io notify mic; do "$CC" --target=x86_64-apple-macosx12.0 -fblocks -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -c "$H/$f.c" -o "$O/$f.o"; done
"$LD" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/coreaudiod" "$O/coreaudiod.o" "$O/objects.o" "$O/oss.o" "$O/io.o" "$O/notify.o" "$O/mic.o" -L"$H" -lSystem "$H/CoreFoundation.tbd"

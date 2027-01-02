#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/logemit   (FreeBSD: llvm21)
set -e
H=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1"
CC=${CC:-/usr/local/llvm21/bin/clang}; LD=${LD64:-/usr/local/llvm21/bin/ld64.lld}
$CC --target=x86_64-apple-macosx14.0 -O1 -ffreestanding -fno-stack-protector -Wall -c "$H/logemit.c" -o "$1/logemit.o"
"$LD" -arch x86_64 -platform_version macos 14.0 14.0 -e _main -o "$1/logemit" "$1/logemit.o" -L"$H" -lSystem

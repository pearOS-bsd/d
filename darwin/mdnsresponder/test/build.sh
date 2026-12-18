#!/bin/sh
# sh test/build.sh OUTDIR -> OUTDIR/dnssdgai   (clang + ld64.lld; CC / LD64 override)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
CC="${CC:-cc}"; LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"
$CC --target=x86_64-apple-macosx12.0 -fblocks -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -c "$H/dnssdgai.c" -o "$O/dnssdgai.o"
"$LD64" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/dnssdgai" "$O/dnssdgai.o" -L"$H" -lSystem
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -c "$H/gai.c" -o "$O/gai.o"
"$LD64" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/gai" "$O/gai.o" -L"$H" -lSystem

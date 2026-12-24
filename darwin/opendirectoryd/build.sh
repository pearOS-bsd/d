#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/opendirectoryd and OUTDIR/odtest   (FreeBSD: llvm21 for ld64.lld; elsewhere set LD64=path/to/ld64.lld, CC=clang)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
CC="${CC:-cc}"; LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"
$CC --target=x86_64-apple-macosx12.0 -fblocks -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -Wno-unused-function -c "$H/opendirectoryd.c" -o "$O/opendirectoryd.o"
# the SHA-crypt of FreeBSD's libcrypt (upstream/freebsd-libcrypt, unmodified) with our headers
for f in crypt-sha256 crypt-sha512 misc; do
	$CC --target=x86_64-apple-macosx12.0 -O2 -ffreestanding -fno-builtin -fno-stack-protector -nostdlibinc -I"$H/crypt-compat" -c "$H/upstream/freebsd-libcrypt/$f.c" -o "$O/$f.o"
done
"$LD64" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/opendirectoryd" "$O/opendirectoryd.o" "$O/crypt-sha256.o" "$O/crypt-sha512.o" "$O/misc.o" -L"$H" -lSystem
# the client that checks the daemon with libxpc alone (test/odtest.c)
$CC --target=x86_64-apple-macosx12.0 -fblocks -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -c "$H/test/odtest.c" -o "$O/odtest.o"
"$LD64" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/odtest" "$O/odtest.o" -L"$H/test" -lSystem

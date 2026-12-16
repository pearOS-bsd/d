#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
#   sh build.sh OUTDIR -> OUTDIR/dnssdcheck and OUTDIR/gai (Mach-O x86_64; clang and ld64.lld of llvm; no Apple SDK)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
LLD=$(ls /usr/local/llvm*/bin/ld64.lld /usr/bin/ld64.lld* 2>/dev/null | tail -1)
for n in dnssdcheck gai; do
	"${CC:-cc}" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/$n.c" -o "$O/$n.o"
	"$LLD" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/$n" "$O/$n.o" -L"$H" -lSystem
	rm "$O/$n.o"
done

#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/powerd and OUTDIR/pstest   (clang and ld64.lld of llvm; on the FreeBSD VM: llvm21)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
LD="${LD:-/usr/local/llvm21/bin/ld64.lld}"; CC="${CC:-cc}"
CF="--target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall"
for f in powerd acpi test/pstest; do "$CC" $CF -c "$H/$f.c" -o "$O/$(basename $f).o"; done
L="-arch x86_64 -platform_version macos 12.0 12.0 -e _main"
"$LD" $L -o "$O/powerd" "$O/powerd.o" "$O/acpi.o" "$H/libSystem.tbd" "$H/CoreFoundation.tbd"
"$LD" $L -o "$O/pstest" "$O/pstest.o" "$H/libSystem.tbd" "$H/CoreFoundation.tbd" "$H/test/IOKit.tbd"

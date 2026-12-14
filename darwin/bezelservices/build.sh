#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/bezelservices and OUTDIR/bsreplay (test)   (on the FreeBSD VM: clang and ld64.lld of llvm21)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
LD="${LD:-/usr/local/llvm21/bin/ld64.lld}"; CC="${CC:-cc}"
cc_() { "$CC" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -I"$H" -c "$1" -o "$2"; }
ld_() { "$LD" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -L"$H" -lSystem "$H/CoreAudio.tbd" "$H/AudioToolbox.tbd" "$H/CoreFoundation.tbd" "$H/CoreGraphics.tbd" "$@"; }
cc_ "$H/apply.c" "$O/apply.o"
cc_ "$H/bezelservices.c" "$O/bezelservices.o"
cc_ "$H/test/replay.c" "$O/replay.o"
ld_ -o "$O/bezelservices" "$O/bezelservices.o" "$O/apply.o"
ld_ -o "$O/bsreplay" "$O/replay.o" "$O/apply.o"

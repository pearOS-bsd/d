#!/bin/sh
# sh build-client.sh OUT   -> OUT/pbclient (Mach-O x86_64, no SDK; CC=clang LD64=ld64.lld on a host, llvm21 on FreeBSD)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
[ -z "$CC" ] && { [ -x /usr/local/llvm21/bin/clang ] && CC=/usr/local/llvm21/bin/clang || CC=cc; }
LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"
T="$O/stubs"; rm -rf "$T"; mkdir -p "$T/ApplicationServices.framework" "$T/CoreFoundation.framework"
stub() { printf -- "--- !tapi-tbd\ntbd-version:     4\ntargets:         [ x86_64-macos ]\ninstall-name:    '%s'\ncurrent-version: 1\nexports:\n  - targets:         [ x86_64-macos ]\n    symbols:         [ ]\n...\n" "$2" > "$1"; }
stub "$T/libSystem.tbd" /usr/lib/libSystem.B.dylib
stub "$T/ApplicationServices.framework/ApplicationServices.tbd" /System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices
stub "$T/CoreFoundation.framework/CoreFoundation.tbd" /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
$CC --target=x86_64-apple-macosx12.0 -nostdlibinc -ffreestanding -fno-builtin -fno-stack-protector -O1 -Wall -c "$H/pbclient.c" -o "$O/pbclient.o"
"$LD64" -arch x86_64 -platform_version macos 12.0 12.0 -undefined dynamic_lookup -o "$O/pbclient" "$O/pbclient.o" -L"$T" -F"$T" -lSystem -framework ApplicationServices -framework CoreFoundation
rm -rf "$T" "$O/pbclient.o"

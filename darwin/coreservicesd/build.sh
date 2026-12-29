#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/coreservicesd (FreeBSD VM: clang + ld64.lld, the Mac's libSystem text stub)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
CC="${CC:-cc}"; LD64="${LD64:-/usr/local/llvm21/bin/ld64.lld}"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/coreservicesd.c" -o "$O/coreservicesd.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/coreservicesd" "$O/coreservicesd.o" -L"$H" -lSystem "$H/CoreFoundation.tbd" "$H/IOKit.tbd" "$H/DiskArbitration.tbd" "$H/CoreServices.tbd" "$H/libicucore.tbd"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/csd-probe.c" -o "$O/csd-probe.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/csd-probe" "$O/csd-probe.o" -L"$H" -lSystem
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/csd-univ.c" -o "$O/csd-univ.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/csd-univ" "$O/csd-univ.o" -L"$H" -lSystem
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -DCSD_LIB -c "$H/coreservicesd.c" -o "$O/csd-lib.o"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -DCSD_LIB -c "$H/csd-univ.c" -o "$O/csd-univ-lib.o"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/csd-selftest.c" -o "$O/csd-selftest.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/csd-selftest" "$O/csd-selftest.o" "$O/csd-lib.o" "$O/csd-univ-lib.o" -L"$H" -lSystem "$H/CoreFoundation.tbd" "$H/IOKit.tbd" "$H/DiskArbitration.tbd" "$H/CoreServices.tbd" "$H/libicucore.tbd"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/csd-capi.c" -o "$O/csd-capi.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/csd-capi" "$O/csd-capi.o" "$O/csd-lib.o" -L"$H" -lSystem "$H/CoreServices.tbd" "$H/CoreFoundation.tbd" "$H/IOKit.tbd" "$H/DiskArbitration.tbd" "$H/libicucore.tbd"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/csd-resv.c" -o "$O/csd-resv.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/csd-resv" "$O/csd-resv.o" -L"$H" -lSystem "$H/CoreServices.tbd" "$H/CoreFoundation.tbd"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/csd-cache.c" -o "$O/csd-cache.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/csd-cache" "$O/csd-cache.o" "$O/csd-lib.o" -L"$H" -lSystem "$H/CoreServices.tbd" "$H/CoreFoundation.tbd" "$H/IOKit.tbd" "$H/DiskArbitration.tbd" "$H/libicucore.tbd"
$CC --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/csd-comp.c" -o "$O/csd-comp.o"
$LD64 -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/csd-comp" "$O/csd-comp.o" -L"$H" -lSystem "$H/CoreServices.tbd"

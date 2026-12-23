#!/bin/sh
# Regenerates libSystem.tbd from the undefined symbols of containermanagerd, mcm and csent (run after adding a call): sh gen-tbd.sh   (needs clang and llvm-nm)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; T="${TMPDIR:-/tmp}/containermanagerd-tbd.$$"; mkdir -p "$T"
F="--target=x86_64-apple-macosx12.0 -fblocks -O1 -ffreestanding -fno-builtin -fno-stack-protector"
for s in "$H/containermanagerd.c" "$H/../common/mcm.c" "$H/../common/csent.c"; do clang $F -c "$s" -o "$T/$(basename "$s").o"; done
syms=$(llvm-nm -u "$T"/*.o | grep -v -E "^$|:$" | LC_ALL=C sort -u | tr '\n' ',' | sed 's/,$//;s/,/, /g'); rm -rf "$T"
cat > "$H/libSystem.tbd" <<E
--- !tapi-tbd
tbd-version:     4
targets:         [ x86_64-macos ]
install-name:    '/usr/lib/libSystem.B.dylib'
current-version: 1351
exports:
  - targets:         [ x86_64-macos ]
    symbols:         [ dyld_stub_binder, $syms ]
...
E

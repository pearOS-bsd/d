#!/bin/sh
# Regenerates libSystem.tbd and CoreFoundation.tbd from the undefined symbols of diagnosticd.c (run after adding a call):
# sh gen-tbd.sh   (needs clang and llvm-nm)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; CC="${CC:-clang}"; NM="${NM:-llvm-nm}"
syms=$($CC --target=x86_64-apple-macosx12.0 -fblocks -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wno-macro-redefined -c "$H/diagnosticd.c" -o - | $NM -u - | awk '{print $NF}')
cf='^_(CF|kCF|_CF|__CF)'
list() { tr '\n' ' ' | sed 's/ *$//;s/ /, /g'; }
cat > "$H/libSystem.tbd" <<E
--- !tapi-tbd
tbd-version:     4
targets:         [ x86_64-macos ]
install-name:    '/usr/lib/libSystem.B.dylib'
current-version: 1351
exports:
  - targets:         [ x86_64-macos ]
    symbols:         [ dyld_stub_binder, $(echo "$syms" | grep -vE "$cf" | list) ]
...
E
cat > "$H/CoreFoundation.tbd" <<E
--- !tapi-tbd
tbd-version:     4
targets:         [ x86_64-macos ]
install-name:    '/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation'
current-version: 5026.6.7
compatibility-version: 150
exports:
  - targets:         [ x86_64-macos ]
    symbols:         [ $(echo "$syms" | grep -E "$cf" | list) ]
...
E

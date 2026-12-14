#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/sine   (on the FreeBSD VM)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"; mkdir -p "$O"
LD="${LD:-/usr/local/llvm21/bin/ld64.lld}"; CC="${CC:-cc}"
"$CC" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/sine.c" -o "$O/sine.o"
"$LD" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/sine" "$O/sine.o" "$H/CoreAudio.tbd" -L"$H" -lSystem
# the other test clients
for p in props record; do
"$CC" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -c "$H/$p.c" -o "$O/$p.o"
"$LD" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/$p" "$O/$p.o" "$H/CoreAudio.tbd" -L"$H" -lSystem
done
cp "$H/later.sh" "$O/later.sh"; chmod 755 "$O/later.sh"
"$CC" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -c "$H/syssound.c" -o "$O/syssound.o"
"$LD" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/syssound" "$O/syssound.o" "$H/AudioToolbox.tbd" "$H/CoreFoundation.tbd" -L"$H" -lSystem
"$CC" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -Wall -Wno-unused-function -c "$H/avplay.c" -o "$O/avplay.o"
"$LD" -arch x86_64 -platform_version macos 12.0 12.0 -e _main -o "$O/avplay" "$O/avplay.o" "$H/libobjc.tbd" "$H/CoreFoundation.tbd" -L"$H" -lSystem
# the tracer of os_log (debugging): DYLD_INSERT_LIBRARIES=oslogtrace.dylib
"$CC" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/oslogtrace.c" -o "$O/oslogtrace.o"
"$LD" -arch x86_64 -platform_version macos 12.0 12.0 -dylib -install_name /usr/local/lib/oslogtrace.dylib -o "$O/oslogtrace.dylib" "$O/oslogtrace.o" "$H/libcxxabi.tbd" "$H/caulk.tbd" -L"$H" -lSystem
# the semaphore IO path on a system whose feature flag reads as off: DYLD_INSERT_LIBRARIES=semaphores.dylib
"$CC" --target=x86_64-apple-macosx12.0 -O1 -ffreestanding -fno-builtin -fno-stack-protector -c "$H/semaphores.c" -o "$O/semaphores.o"
"$LD" -arch x86_64 -platform_version macos 12.0 12.0 -dylib -install_name /usr/local/lib/semaphores.dylib -o "$O/semaphores.dylib" "$O/semaphores.o" -L"$H" -lSystem

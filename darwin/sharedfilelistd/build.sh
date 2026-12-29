#!/bin/sh
# sh build.sh [OUT]   (on a Mac) -> OUT/sharedfilelistd.  The wire classes are those of the framework, from the
# repository CoreServices beside this one (SFL=<its SharedFileList directory> to use another).
set -e
H="$(cd "$(dirname "$0")" && pwd)"
O="${1:-$H/out}"
SFL="${SFL:-$H/../../../CoreServices/SharedFileList}"
mkdir -p "$O"
clang -arch x86_64 -O2 -fobjc-arc -fblocks -Wall -Werror -Wno-unused-parameter -mmacosx-version-min=13.0 -I"$SFL" \
	-framework Foundation -framework CoreServices -lbsm -o "$O/sharedfilelistd" "$H/sharedfilelistd.m" "$SFL/SFLWire.m"
codesign -f -s - "$O/sharedfilelistd"

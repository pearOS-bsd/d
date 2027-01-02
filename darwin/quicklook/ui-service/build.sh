#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/QuickLookUIService.xpc, the Quick Look UI service of pearOS as an XPC bundle (FreeBSD: llvm21; elsewhere CC=clang LD64=path/to/ld64.lld)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"
B="$O/QuickLookUIService.xpc/Contents"
mkdir -p "$B/MacOS"
cp "$H/Info.plist" "$B/Info.plist"
P=/System/Library/PrivateFrameworks; F=/System/Library/Frameworks
# as Apple's program (LC_BUILD_VERSION of its 26.7.2 build): with an older SDK version AppKit draws the old look
export MINOS=26.7 SDKVER=26.7.2
# the frameworks Apple's program links; the classes of the display bundles come from them
FRAMEWORKS="QuickLookUI=$F/QuickLookUI.framework/Versions/A/QuickLookUI QuickLook=$F/QuickLook.framework/Versions/A/QuickLook AppKit=$F/AppKit.framework/Versions/C/AppKit ViewBridge=$P/ViewBridge.framework/Versions/A/ViewBridge QuartzCore=$F/QuartzCore.framework/Versions/A/QuartzCore MarkupUI=$P/MarkupUI.framework/Versions/A/MarkupUI QuickLookNonBaseSystem=$P/QuickLookNonBaseSystem.framework/Versions/A/QuickLookNonBaseSystem ScreenTimeUI=$P/ScreenTimeUI.framework/Versions/A/ScreenTimeUI" \
	sh "$H/../../common/build-objc.sh" "$B/MacOS/QuickLookUIService" "$H/main.m" "$H/Service.m"

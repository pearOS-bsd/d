#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/com.apple.appkit.xpc.openAndSavePanelService.xpc, the Open and Save panel service of pearOS as an XPC bundle (FreeBSD: llvm21; elsewhere CC=clang LD64=path/to/ld64.lld)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"
N=com.apple.appkit.xpc.openAndSavePanelService
B="$O/$N.xpc/Contents"
mkdir -p "$B/MacOS" "$B/Resources"
cp "$H/Info.plist" "$B/Info.plist"
# the localizations the service claims: AppKit picks the language of the panel among the main bundle's (the directories of Apple's bundle; no Apple file in them)
for l in ar ca cs da de el en_AU en_GB en es_419 es fi fr_CA fr he hi hr hu id it ja ko ms nl no pl pt_PT pt ro ru sk sl sv th tr uk vi zh_CN zh_HK zh_TW; do mkdir -p "$B/Resources/$l.lproj"; done
P=/System/Library/PrivateFrameworks; F=/System/Library/Frameworks
SYMBOLS_AppKit="_NSSidebarTrackingAdapterNoSidebar, __NSSavePanelInitOptionKeyService, __NSSavePanelInitOptionKeyPID, __NSSavePanelInitOptionKeyAuditToken, __NSSavePanelPAPerfOperation, __NSSavePanelPAPerfOperationMarkInterval"
export SYMBOLS_AppKit
# as Apple's program (LC_BUILD_VERSION of its 26.7.2 build): with an older SDK version AppKit draws the panel with the old control sizes
export MINOS=26.7 SDKVER=26.7.2
FRAMEWORKS="AppKit=$F/AppKit.framework/Versions/C/AppKit ViewBridge=$P/ViewBridge.framework/Versions/A/ViewBridge FinderKit=$P/FinderKit.framework/Versions/A/FinderKit Security=$F/Security.framework/Versions/A/Security" \
	sh "$H/../../common/build-objc.sh" "$B/MacOS/$N" "$H/main.m" "$H/Service.m" "$H/Panels.m"

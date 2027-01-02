#!/bin/sh
# sh build.sh OUTDIR -> OUTDIR/com.apple.quicklook.ThumbnailsAgent, the thumbnail agent of pearOS (FreeBSD: llvm21; elsewhere CC=clang LD64=path/to/ld64.lld)
set -e
H="$(cd "$(dirname "$0")" && pwd)"; O="${1:-$H/out}"
P=/System/Library/PrivateFrameworks; F=/System/Library/Frameworks
FRAMEWORKS="QuickLook=$F/QuickLook.framework/Versions/A/QuickLook QuickLookThumbnailing=$F/QuickLookThumbnailing.framework/Versions/A/QuickLookThumbnailing QuickLookThumbnailingDaemon=$P/QuickLookThumbnailingDaemon.framework/Versions/A/QuickLookThumbnailingDaemon QuickLookSupport=$P/QuickLookSupport.framework/Versions/A/QuickLookSupport UniformTypeIdentifiers=$F/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers Security=$F/Security.framework/Versions/A/Security" \
	sh "$H/../../common/build-objc.sh" "$O/com.apple.quicklook.ThumbnailsAgent" "$H/main.m"

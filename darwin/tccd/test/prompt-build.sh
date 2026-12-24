#!/bin/sh
# sh prompt-build.sh OUTDIR   (on a Mac) -> OUTDIR/TCCPrompt.app, an application with a microphone purpose string whose program calls TCCAccessRequest
set -e
H="$(cd "$(dirname "$0")" && pwd)"; A="$1/TCCPrompt.app/Contents"; mkdir -p "$A/MacOS"
clang -arch "${ARCH:-$(uname -m)}" -mmacosx-version-min=14.0 "$H/prompt.c" -o "$A/MacOS/TCCPrompt" -framework CoreFoundation -F/System/Library/PrivateFrameworks -framework TCC
cat > "$A/Info.plist" <<'P'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>TCCPrompt</string>
<key>CFBundleIdentifier</key><string>com.pearos.test.tccprompt</string>
<key>CFBundleName</key><string>TCCPrompt</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>NSMicrophoneUsageDescription</key><string>This test records a short sound.</string>
</dict></plist>
P
codesign -f -s - "$1/TCCPrompt.app"

#!/bin/sh
# sh uitest.sh SERVICE.xpc OUTDIR [--sandbox] : on a Mac, in the logged-in user's session: builds uitest as an application that holds a copy of SERVICE under
# the name org.pearos.test.QuickLookUIService, runs it against Apple's service and against that copy on the same files, and leaves apple.txt / ours.txt and the
# pictures of the panel in OUTDIR.  --sandbox signs the copy with the public sandbox entitlements of Apple's service (the private ones cannot be signed ad hoc).
set -e
H="$(cd "$(dirname "$0")" && pwd)"; S="$1"; O="$2"
A="$O/uitest.app/Contents"; X="$A/XPCServices/org.pearos.test.QuickLookUIService.xpc"
rm -rf "$O/uitest.app" "$O/apple" "$O/ours" "$O/apple.txt" "$O/ours.txt" "$O/apple.err" "$O/ours.err"
mkdir -p "$A/MacOS" "$A/XPCServices" "$O/files/folder" "$O/apple" "$O/ours"
cat_plist() { plutil -create xml1 "$1"; shift; while [ $# -gt 1 ]; do plutil -insert "$1" -string "$2" "$H_PL"; shift 2; done; }
H_PL="$A/Info.plist"
cat_plist "$A/Info.plist" CFBundleIdentifier org.pearos.test.uitest CFBundleExecutable uitest CFBundlePackageType APPL CFBundleName uitest
clang -fobjc-arc -framework Cocoa -framework Quartz -o "$A/MacOS/uitest" "$H/uitest.m"
cp -R "$S" "$X"
plutil -replace CFBundleIdentifier -string org.pearos.test.QuickLookUIService "$X/Contents/Info.plist"
if [ "$3" = --sandbox ]; then
	codesign -f -s - --entitlements "$H/service.entitlements" "$X"
else
	codesign -f -s - "$X"
fi
codesign -f -s - "$O/uitest.app"
F="$O/files"
printf 'hello quick look\nsecond line\n' > "$F/a.txt"
sips -s format png /System/Library/CoreServices/DefaultDesktop.heic -Z 600 --out "$F/b.png" >/dev/null
cupsfilter "$F/a.txt" > "$F/c.pdf" 2>/dev/null
cp "$F/a.txt" "$F/folder/"
# one process per file: a service that dies on one file does not spoil the next
for n in a.txt b.png c.pdf folder; do
	mkdir -p "$O/apple/$n" "$O/ours/$n"
	"$A/MacOS/uitest" --shot "$O/apple/$n" "$F/$n" >> "$O/apple.txt" 2>> "$O/apple.err" || echo "apple run of $n: exit $?"
	"$A/MacOS/uitest" --shot "$O/ours/$n" --service org.pearos.test.QuickLookUIService "$F/$n" >> "$O/ours.txt" 2>> "$O/ours.err" || echo "our run of $n: exit $?"
done
# several files in one panel (without the resize call): the service is then asked for text and folders too
mkdir -p "$O/apple/seq" "$O/ours/seq"
"$A/MacOS/uitest" --no-resize --shot "$O/apple/seq" "$F/b.png" "$F/a.txt" "$F/folder" "$F/c.pdf" >> "$O/apple.txt" 2>> "$O/apple.err" || echo "apple sequence: exit $?"
"$A/MacOS/uitest" --no-resize --shot "$O/ours/seq" --service org.pearos.test.QuickLookUIService "$F/b.png" "$F/a.txt" "$F/folder" "$F/c.pdf" >> "$O/ours.txt" 2>> "$O/ours.err" || echo "our sequence: exit $?"
sed -e "s/org.pearos.test.QuickLookUIService/com.apple.quicklook.QuickLookUIService/" "$O/ours.txt" | diff "$O/apple.txt" - && echo same || true

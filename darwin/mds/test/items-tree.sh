#!/bin/sh
# the test tree of the mdls differential (same bytes on the Mac and on the lab VM): sh items-tree.sh ROOT   (needs python3; nothing here comes from Apple)
R="$1"; rm -rf "$R"; mkdir -p "$R/plain" "$R/media" "$R/apps/Demo.app/Contents/MacOS" "$R/odd"
cd "$R/plain"
echo "hello spotlight" > note.txt; echo hi > hello; printf '#!/bin/sh\necho hi\n' > run.sh; chmod +x run.sh; echo a > x.zzz; echo a > Y.QQQ; echo a > "sp ace.xyzw"; echo a > file.; echo a > dot.tar.gz; echo '{}' > data.json
mkdir folder.zzz sub; echo x > .hidden
cd "$R/media"
python3 - <<'PY'
import zlib, struct
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
def png(path, w, h, ct, depth=8, extra=b''):
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ct]
    raw = b''.join(b'\0' + bytes([(x * 7 + y * 3) & 255 for x in range(w * ch * depth // 8)]) for y in range(h))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, depth, ct, 0, 0, 0)) + extra + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
png('rgb.png', 20, 10, 2); png('rgba.png', 16, 16, 6); png('gray.png', 8, 8, 0); png('ga.png', 8, 8, 4)
png('phys.png', 20, 10, 2, 8, chunk(b'pHYs', struct.pack('>IIB', 5669, 5669, 1)))
open('a.gif', 'wb').write(b'GIF89a' + struct.pack('<HH', 5, 4) + b'\x80\x00\x00' + b'\0\0\0\xff\xff\xff' + b'\x2c' + struct.pack('<HHHH', 0, 0, 5, 4) + b'\0\x02\x02\x44\x01\0;')
open('m.pdf', 'wb').write(b'%PDF-1.4\n1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n2 0 obj<</Type/Pages/Kids[3 0 R]/Count 1>>endobj\n3 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 100 100]>>endobj\ntrailer<</Root 1 0 R/Size 4>>\n%%EOF\n')
# AIFF: 24000 Hz, 2 channels, 16 bit, 12000 frames (0.5 s)
frames = 12000; ext80 = struct.pack('>HQ', 16383 + 14, 24000 << (63 - 14))
comm = b'COMM' + struct.pack('>IHIH', 18, 2, frames, 16) + ext80
ssnd = b'SSND' + struct.pack('>III', 8 + frames * 4, 0, 0) + b'\0' * (frames * 4)
body = b'AIFF' + comm + ssnd; open('t.aiff', 'wb').write(b'FORM' + struct.pack('>I', len(body)) + body)
# WAVE: 8000 Hz mono 8 bit, 4000 frames
fmt = b'fmt ' + struct.pack('<IHHIIHH', 16, 1, 1, 8000, 8000, 1, 8); data = b'data' + struct.pack('<I', 4000) + b'\x80' * 4000
body = b'WAVE' + fmt + data; open('t.wav', 'wb').write(b'RIFF' + struct.pack('<I', len(body)) + body)
PY
cd "$R/apps/Demo.app/Contents"
cat > Info.plist <<'PL'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>CFBundleIdentifier</key><string>xyz.pearos.demo</string><key>CFBundleExecutable</key><string>Demo</string><key>CFBundleName</key><string>Demo</string>
<key>CFBundlePackageType</key><string>APPL</string><key>CFBundleShortVersionString</key><string>2.5</string><key>CFBundleVersion</key><string>25</string><key>NSHumanReadableCopyright</key><string>Copyright 2026 Demo</string></dict></plist>
PL
python3 - <<'PY'
import struct
# a fat file with an x86_64 and an arm64 Mach-O header: 0xcafebabe, 2 archs (cputype, subtype, offset, size, align)
mh = lambda cpu: struct.pack('<IIIIIIII', 0xfeedfacf, cpu, 0, 2, 0, 0, 0, 0)
fat = struct.pack('>II', 0xcafebabe, 2) + struct.pack('>IIIII', 0x01000007, 3, 0x1000, 32, 12) + struct.pack('>IIIII', 0x0100000c, 0, 0x2000, 32, 12)
open('MacOS/Demo', 'wb').write(fat.ljust(0x1000, b'\0') + mh(0x01000007).ljust(0x1000, b'\0') + mh(0x0100000c))
PY
chmod +x MacOS/Demo
cd "$R/odd"; echo "x" > "ü.ñññ"; ln -s ../plain/hello link1; mkdir -p empty
# fixed times (the Mac's creation dates cannot be set, the test hides them)
find "$R" -exec touch -t 202601021530.45 {} + 2>/dev/null

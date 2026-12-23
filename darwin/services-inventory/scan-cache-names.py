#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
# python3 scan-cache-names.py CACHEDIR OUT.json
# Static "who asks for this name": finds every C string that looks like a service name (com.*, org.*, net.*, io.*) in the __TEXT of the images of a dyld shared cache of a Mac
# (CACHEDIR has dyld_shared_cache_x86_64h, .01 ... .NN and the .map file written by `dyld_shared_cache_util -map`/ipsw) and writes {string: [image path, ...]} (up to 60 images each).
# The cache stays outside the repositories; only this derived JSON (names and image paths) is used by build-table.py.
import re, struct, bisect, json, os, sys, collections, glob
D = sys.argv[1].rstrip('/') + '/'
imgs = []; cur = None
for line in open(glob.glob(D + '*.map')[0], errors='replace'):
    if line.startswith('/'): cur = line.strip()
    elif cur and '__TEXT' in line:
        a = line.split(); imgs.append((int(a[1], 16), int(a[3], 16), cur)); cur = None
imgs.sort(); starts = [i[0] for i in imgs]
def img_of(addr):
    k = bisect.bisect_right(starts, addr) - 1
    return imgs[k][2] if k >= 0 and imgs[k][0] <= addr < imgs[k][1] else None
pat = re.compile(rb'\x00((?:com|org|net|io|de)\.[A-Za-z0-9][\x21-\x7e]{4,110})(?=\x00)')
names = collections.defaultdict(set)
files = sorted(f for f in glob.glob(D + 'dyld_shared_cache_x86_64h*') if not f.endswith(('.map', '.atlas', '.json')))
for f in files:
    with open(f, 'rb') as fh:
        hdr = fh.read(0x200); moff, mcnt = struct.unpack_from('<II', hdr, 0x10)
        fh.seek(moff); maps = [struct.unpack('<QQQII', fh.read(32)) for _ in range(mcnt)]
        for addr, size, off, mx, ip in (m for m in maps if m[4] & 4):     # the executable mapping holds __TEXT and its cstrings
            fh.seek(off); left = size; pos = off; tail = b''
            while left > 0:
                n = min(64 << 20, left); buf = tail + fh.read(n); base = pos - len(tail)
                for m in pat.finditer(buf):
                    im = img_of(addr + (base + m.start(1) - off))
                    if im: names[m.group(1).decode()].add(im)
                tail = buf[-200:]; pos += n; left -= n
json.dump({k: sorted(v)[:60] for k, v in names.items()}, open(sys.argv[2], 'w'))
print(len(names), 'names')

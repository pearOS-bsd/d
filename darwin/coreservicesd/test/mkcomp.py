#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""mkcomp.py DIR: a component bundle of our own, DIR/PearTest.component ('tst '/'pear'/'pear', x86_64 and arm64), for test/comp-mac.sh."""
import os, plistlib, struct, sys

res = os.path.join(sys.argv[1], 'PearTest.component', 'Contents', 'Resources')
os.makedirs(res, exist_ok=True)
with open(os.path.join(res, '..', 'Info.plist'), 'wb') as f:
    plistlib.dump({'CFBundleIdentifier': 'com.pearos.test.component', 'CFBundlePackageType': 'thng'}, f)
spec = lambda t, i: t + struct.pack('>h', i)
# ComponentResource with its extension: description, code, name, info, icon, version, register flags (8: several platforms), icon family, platforms
thng = b'tst pearpear' + struct.pack('>II', 0, 0) + spec(b'\0' * 4, 0) * 4
thng += struct.pack('>IIhI', 0x10000, 8, 0, 2)
for platform in (8, 9):
    thng += struct.pack('>I', 0) + spec(b'dlle', 128) + struct.pack('>h', platform)
data = struct.pack('>I', len(thng)) + thng
# the resource map: a copy of the header, handle, file reference, attributes, type list and name list offsets, one type with one reference (id 128)
types = struct.pack('>H4sHH', 0, b'thng', 0, 10) + struct.pack('>hhI', 128, -1, 0) + b'\0' * 4
maplen = 28 + len(types)
head = struct.pack('>IIII', 256, 256 + len(data), len(data), maplen)
rmap = head + struct.pack('>IHHHH', 0, 0, 0, 28, maplen) + types
with open(os.path.join(res, 'PearTest.rsrc'), 'wb') as f:
    f.write(head + b'\0' * 240 + data + rmap)

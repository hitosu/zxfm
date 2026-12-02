# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
# Compare two FM-1 packages: the flash image's first slot block (0x4000-0x5000) and the update loader (ota.bin).
import sys, hashlib
def logical(f):
    o = bytearray()
    for i in range(20):
        o += f[i * 0x30:i * 0x30 + 0x2F]
    o += f[20 * 0x30:]
    return bytes(o)
def product(f):
    s = ""
    for i in range(20):
        m = f[i * 0x30 + 0x2F]
        if m != 0x7D:
            s += chr((m - i - 1) & 0xFF)
    return s
def jl(b):
    b = bytearray(b); k = 0xFFFF
    for i in range(len(b)):
        b[i] ^= k & 0xFF
        k = ((k << 1) ^ (0x1021 if k & 0x8000 else 0)) & 0xFFFF
    return bytes(b)
def entries(img):
    h = jl(img[:0x40]); n = int.from_bytes(h[8:10], "little"); r = {}
    for i in range(n):
        e = jl(img[0x40 + i * 0x50:0x40 + (i + 1) * 0x50])
        t = int.from_bytes(e[0:2], "little"); off = int.from_bytes(e[8:12], "little"); ln = int.from_bytes(e[12:16], "little")
        name = e[16:].split(b"\0")[0].decode("latin1", "replace")
        r[t] = (off, ln, name)
    return r
pk = []
for p in sys.argv[1:3]:
    f = open(p, "rb").read(); img = logical(f); e = entries(img)
    fo, fl, fn = e[0]; oo, ol, on = e[100]
    flash = img[fo:fo + fl]; ota = img[oo:oo + ol]
    pk.append((product(f), flash, ota))
    print(p.split("/")[-1], product(f), "flash.bin", fn, fl, "B; ota.bin", on, ol, "B")
a, b = pk
print("first slot block 0x4000-0x5000 equal:", a[1][0x4000:0x5000] == b[1][0x4000:0x5000], hashlib.sha256(b[1][0x4000:0x5000]).hexdigest()[:16])
print("update loader equal:", a[2] == b[2], hashlib.sha256(b[2]).hexdigest()[:16])
print("boot area 0-0x4000 equal:", a[1][:0x4000] == b[1][:0x4000])

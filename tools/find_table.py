"""Offline check: find Vodka's 'accessibility' runtime object and its method table in vodka.exe (same search the mod does in memory)."""
import struct, sys
d = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec = struct.unpack_from('<H', d, pe + 6)[0]
opt = pe + 24
base = struct.unpack_from('<Q', d, opt + 24)[0]
secs = []
for i in range(nsec):
    s = opt + struct.unpack_from('<H', d, pe + 20)[0] + 40 * i
    name, vsz, va, rsz, raw = struct.unpack_from('<8sIIII', d, s)
    secs.append((name.rstrip(b'\0'), va, vsz, raw, rsz))
img = bytearray(max(va + vsz for _, va, vsz, _, _ in secs))
for _, va, vsz, raw, rsz in secs:
    img[va:va + min(vsz, rsz)] = d[raw:raw + min(vsz, rsz)]
q = lambda o: struct.unpack_from('<Q', img, o)[0]
inimg = lambda p: base <= p < base + len(img)
hits = []
i = img.find(b'accessibility')
while i >= 0:
    a = base + i
    for o in range(0, len(img) - 24, 8):
        if q(o) == a and q(o + 8) == 13:
            for vo in (o - 8, o + 16):
                v = q(vo)
                if inimg(v):
                    t = v - base
                    m = [q(t + 8 * k) for k in range(22)]
                    if m[1] == m[2] and m[13] == m[21] and m[10] == m[14] and m[8] != m[9]:
                        hits.append((hex(a), hex(base + vo), hex(v)))
    i = img.find(b'accessibility', i + 1)
print(hits)

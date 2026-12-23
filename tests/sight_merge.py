"""Joins the parts of a sight list made with --bake-sight --shard k --shards n. Usage: sight_merge.py out.bin part..."""
import struct, sys
SQUARES, SHUT = 32 * 56, 0xFFFF
which, sets, triangles = [SHUT] * SQUARES, {}, set()
for path in sys.argv[2:]:
    data = open(path, "rb").read()
    tris, count = struct.unpack_from("<II", data)
    triangles.add(tris)
    cells = struct.unpack_from(f"<{SQUARES}H", data, 8)
    start = 8 + SQUARES * 2
    size = (len(data) - start) // max(count, 1)
    for square, k in enumerate(cells):
        if k != SHUT:
            assert square not in sets, "two parts cover the same square"
            sets[square] = data[start + k * size : start + (k + 1) * size]
assert len(triangles) == 1, "the parts come from different maps"
out = b""
for n, square in enumerate(sorted(sets)):
    which[square] = n
    out += sets[square]
open(sys.argv[1], "wb").write(struct.pack("<II", triangles.pop(), len(sets)) + struct.pack(f"<{SQUARES}H", *which) + out)
print(f"{sys.argv[1]}: {len(sets)} squares")

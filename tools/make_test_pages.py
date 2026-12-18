"""Writes small AXTP paged-atlas test dumps into testdata/ (same layout as the engine's BakedPageHeader dumps)."""
import struct, pathlib

out = pathlib.Path(__file__).resolve().parent.parent / "testdata"
MAGIC = 0x50545841

def header(fmt, size, layers, mips):
    return struct.pack("<6I", MAGIC, 1, fmt, size, layers, mips)

def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

PAL = [(230, 60, 60), (60, 200, 90), (70, 110, 240), (240, 200, 60), (190, 80, 220)]

def layer_color(layer, bx, by):
    base = PAL[layer % len(PAL)]
    k = (bx // 4 + by // 4) & 1
    return tuple(c if k else c // 3 for c in base)

def rgba8(size, layers, mips):
    data = bytearray()
    for l in range(layers):
        for m in range(mips):
            s = max(size >> m, 1)
            for y in range(s):
                for x in range(s):
                    r, g, b = layer_color(l, x * (size // s), y * (size // s))
                    data += bytes((r, g, b, 255 if (x + y) % 17 else 128))
    return header(4, size, layers, mips) + bytes(data)

def bc1(size, layers, mips):
    data = bytearray()
    for l in range(layers):
        for m in range(mips):
            s = max(size >> m, 1)
            nb = (s + 3) // 4
            for by in range(nb):
                for bx in range(nb):
                    c0 = rgb565(*layer_color(l, bx * 4 * (size // s), by * 4 * (size // s)))
                    data += struct.pack("<HHI", max(c0, 1), 0, 0)
    return header(13, size, layers, mips) + bytes(data)

def astc(size, layers, mips, fmt, bw, bh):
    data = bytearray()
    for l in range(layers):
        for m in range(mips):
            s = max(size >> m, 1)
            nbx, nby = (s + bw - 1) // bw, (s + bh - 1) // bh
            for by in range(nby):
                for bx in range(nbx):
                    r, g, b = layer_color(l, bx * bw * (size // s), by * bh * (size // s))
                    # void extent block, LDR, no extent
                    data += bytes((0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF))
                    data += struct.pack("<4H", r * 257, g * 257, b * 257, 65535)
    return header(fmt, size, layers, mips) + bytes(data)

(out / "pages_rgba8.axtp").write_bytes(rgba8(128, 4, 8))
(out / "pages_bc1.axtp").write_bytes(bc1(256, 3, 9))
(out / "pages_astc6x6.axtp").write_bytes(astc(128, 2, 8, 67, 6, 6))
print("ok")

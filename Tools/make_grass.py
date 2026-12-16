"""Procedural tileable grass texture (stdlib only): writes a 64x64 RGB PNG (PSX style: low-res).

    python tools/make_grass.py grass.png
    build/.../texcook grass.png assets/pack/785/grass_texture/grass.dds --format bc1
"""
import random
import struct
import sys
import zlib

SIZE = 64


def value_noise(cells, seed):
    rnd = random.Random(seed)
    grid = [[rnd.random() for _ in range(cells)] for _ in range(cells)]
    step = SIZE / cells
    out = [[0.0] * SIZE for _ in range(SIZE)]
    for y in range(SIZE):
        gy = y / step
        y0 = int(gy) % cells
        y1 = (y0 + 1) % cells
        ty = gy - int(gy)
        ty = ty * ty * (3 - 2 * ty)
        for x in range(SIZE):
            gx = x / step
            x0 = int(gx) % cells
            x1 = (x0 + 1) % cells
            tx = gx - int(gx)
            tx = tx * tx * (3 - 2 * tx)
            a = grid[y0][x0] + (grid[y0][x1] - grid[y0][x0]) * tx
            b = grid[y1][x0] + (grid[y1][x1] - grid[y1][x0]) * tx
            out[y][x] = a + (b - a) * ty
    return out


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else "grass.png"
    octaves = [(2, 0.45, 1), (4, 0.3, 2), (16, 0.15, 3), (64, 0.1, 4)]
    layers = [(value_noise(cells, seed), weight) for cells, weight, seed in octaves]
    dry = value_noise(2, 9)
    rnd = random.Random(785)
    rows = bytearray()
    for y in range(SIZE):
        rows.append(0)
        for x in range(SIZE):
            n = sum(layer[y][x] * w for layer, w in layers)
            blade = rnd.random() * 0.25 - 0.125
            light = 0.72 + 0.5 * n + blade
            d = max(0.0, dry[y][x] - 0.55) * 1.6
            r = (66 + 55 * d) * light
            g = (84 + 18 * d) * light
            b = (48 + 8 * d) * light
            rows += bytes(max(0, min(255, int(c))) for c in (r, g, b))
    png = b"\x89PNG\r\n\x1a\n"
    for tag, data in ((b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0)),
                      (b"IDAT", zlib.compress(bytes(rows), 9)), (b"IEND", b"")):
        png += struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(png)


if __name__ == "__main__":
    main()

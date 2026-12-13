"""Draws assets/soroban.ico, the app icon: the abacus from draw_app_icon in src/ui.cpp on a
navy tile, in the Matsuri colours. Standard library only.

    python tools/make_icon.py
"""

import pathlib
import struct
import zlib

SIZES = [16, 20, 24, 32, 40, 48, 64, 256]
SAMPLES = 4  # per axis, for anti-aliasing

NAVY = (0x1E, 0x22, 0x35)
VERMILION = (0xFF, 0x5A, 0x3C)
CREAM = (0xF6, 0xEE, 0xDF)
BEAD_COLORS = [(0xFF, 0xB6, 0x27), (0x6B, 0xD6, 0x8A), (0x5B, 0x8D, 0xEF)]

TILE_RADIUS = 0.22
# The abacus sits in this part of the tile.
ABACUS_LEFT = 0.10
ABACUS_SIZE = 0.80

# Abacus geometry, in the same units as draw_app_icon in src/ui.cpp.
FRAME = (0.08, 0.14, 0.92, 0.86)
FRAME_WIDTH = 0.09
BEAM_Y = 0.40
BEAM_WIDTH = FRAME_WIDTH * 0.7
ROD_WIDTH = 0.04
RODS = [0.29, 0.50, 0.71]
BEADS_Y = [0.28, 0.56, 0.71]
BEAD_HALF_WIDTH = 0.10
BEAD_HALF_HEIGHT = 0.065


def in_round_rect(x, y, left, top, right, bottom, radius):
    if x < left or x > right or y < top or y > bottom:
        return False
    cx = min(max(x, left + radius), right - radius)
    cy = min(max(y, top + radius), bottom - radius)
    return (x - cx) ** 2 + (y - cy) ** 2 <= radius**2


def abacus_color(u, v):
    """Colour of the abacus at (u, v) in abacus units, or None. Later shapes are on top."""
    color = None
    left, top, right, bottom = FRAME

    for rod in RODS:
        if abs(u - rod) <= ROD_WIDTH / 2 and top <= v <= bottom:
            color = CREAM

    for rod, bead_color in zip(RODS, BEAD_COLORS):
        for bead_y in BEADS_Y:
            if in_round_rect(u, v, rod - BEAD_HALF_WIDTH, bead_y - BEAD_HALF_HEIGHT,
                             rod + BEAD_HALF_WIDTH, bead_y + BEAD_HALF_HEIGHT, BEAD_HALF_HEIGHT):
                color = bead_color

    if left <= u <= right and abs(v - BEAM_Y) <= BEAM_WIDTH / 2:
        color = VERMILION

    half = FRAME_WIDTH / 2
    in_outer = in_round_rect(u, v, left - half, top - half, right + half, bottom + half,
                             FRAME_WIDTH + half)
    in_inner = in_round_rect(u, v, left + half, top + half, right - half, bottom - half,
                             FRAME_WIDTH - half)
    if in_outer and not in_inner:
        color = VERMILION

    return color


def sample(x, y):
    """RGBA at (x, y) in tile units 0..1."""
    if not in_round_rect(x, y, 0.0, 0.0, 1.0, 1.0, TILE_RADIUS):
        return (0, 0, 0, 0)
    u = (x - ABACUS_LEFT) / ABACUS_SIZE
    v = (y - ABACUS_LEFT) / ABACUS_SIZE
    color = abacus_color(u, v) or NAVY
    return (*color, 255)


def render(size):
    rows = []
    for py in range(size):
        row = bytearray()
        for px in range(size):
            r = g = b = a = 0
            for sy in range(SAMPLES):
                for sx in range(SAMPLES):
                    x = (px + (sx + 0.5) / SAMPLES) / size
                    y = (py + (sy + 0.5) / SAMPLES) / size
                    sr, sg, sb, sa = sample(x, y)
                    r += sr * sa
                    g += sg * sa
                    b += sb * sa
                    a += sa
            if a == 0:
                row += bytes(4)
            else:
                row += bytes((r // a, g // a, b // a, a // (SAMPLES * SAMPLES)))
        rows.append(bytes(row))
    return rows


def png(size, rows):
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    raw = b"".join(b"\x00" + row for row in rows)
    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    images = [png(size, render(size)) for size in SIZES]

    # ICO: header, one directory entry per image, then the PNGs.
    data = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    for size, image in zip(SIZES, images):
        dimension = size % 256  # 0 means 256
        data += struct.pack("<BBBBHHII", dimension, dimension, 0, 0, 1, 32, len(image), offset)
        offset += len(image)
    data += b"".join(images)

    path = pathlib.Path(__file__).resolve().parent.parent / "assets" / "soroban.ico"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(data)
    print(f"wrote {path} ({len(data)} bytes)")


if __name__ == "__main__":
    main()

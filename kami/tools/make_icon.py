"""Draws assets/kami.ico, the app icon: a sheet of paper (紙) with a folded corner and lines of
text on a navy tile, the same picture as draw_app_icon in src/ui.cpp, in the Matsuri colours.
Standard library only.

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
GREY = (0x8D, 0x93, 0xB0)

TILE_RADIUS = 0.22
LEFT, TOP, RIGHT, BOTTOM = 0.24, 0.14, 0.76, 0.86
FOLD = 0.16
LINE_HALF = 0.03


def in_round_rect(x, y, left, top, right, bottom, radius):
    if x < left or x > right or y < top or y > bottom:
        return False
    cx = min(max(x, left + radius), right - radius)
    cy = min(max(y, top + radius), bottom - radius)
    return (x - cx) ** 2 + (y - cy) ** 2 <= radius**2


def paper_color(x, y):
    """Colour of the sheet at (x, y), or None."""
    if not (LEFT <= x <= RIGHT and TOP <= y <= BOTTOM):
        return None
    # The folded corner: cut off above the diagonal, the fold itself in grey.
    if x > RIGHT - FOLD and y < TOP + FOLD:
        if (x - (RIGHT - FOLD)) > (y - TOP):
            return None
        return GREY
    for i in range(4):
        line_y = TOP + 0.26 + 0.12 * i
        line_right = LEFT + (RIGHT - LEFT) * 0.55 if i == 3 else RIGHT - 0.08
        if abs(y - line_y) <= LINE_HALF and LEFT + 0.08 <= x <= line_right:
            return VERMILION if i == 0 else NAVY
    return CREAM


def sample(x, y):
    """RGBA at (x, y) in tile units 0..1."""
    if not in_round_rect(x, y, 0.0, 0.0, 1.0, 1.0, TILE_RADIUS):
        return (0, 0, 0, 0)
    color = paper_color(x, y) or NAVY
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

    path = pathlib.Path(__file__).resolve().parent.parent / "assets" / "kami.ico"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(data)
    print(f"wrote {path} ({len(data)} bytes)")

    preview = pathlib.Path(__file__).resolve().parent.parent / "obj" / "icon_preview.png"
    preview.parent.mkdir(exist_ok=True)
    preview.write_bytes(images[-1])


if __name__ == "__main__":
    main()

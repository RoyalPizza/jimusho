"""Draws assets/fude.ico, the app icon: a writing brush (筆) and its vermilion stroke on a navy
tile, the same picture as draw_app_icon in src/ui.cpp, in the Matsuri colours. Standard library
only.

    python tools/make_icon.py
"""

import math
import pathlib
import struct
import zlib

SIZES = [16, 20, 24, 32, 40, 48, 64, 256]
SAMPLES = 4  # per axis, for anti-aliasing

NAVY = (0x1E, 0x22, 0x35)
VERMILION = (0xFF, 0x5A, 0x3C)
CREAM = (0xF6, 0xEE, 0xDF)
MARIGOLD = (0xFF, 0xB6, 0x27)

TILE_RADIUS = 0.22

# The brush lies along a line from its tip to the end of its handle (tile units 0..1).
TIP = (0.30, 0.70)
END = (0.84, 0.16)
TIP_LENGTH = 0.24  # share of the brush that is hair
FERRULE_LENGTH = 0.10
TIP_HALF_WIDTH = 0.085
FERRULE_HALF_WIDTH = 0.08
HANDLE_HALF_WIDTH = 0.055

# The stroke the brush has just painted.
STROKE_START = (0.13, 0.86)
STROKE_END = (0.36, 0.76)
STROKE_HALF_WIDTH = 0.045


def in_round_rect(x, y, left, top, right, bottom, radius):
    if x < left or x > right or y < top or y > bottom:
        return False
    cx = min(max(x, left + radius), right - radius)
    cy = min(max(y, top + radius), bottom - radius)
    return (x - cx) ** 2 + (y - cy) ** 2 <= radius**2


def segment_distance(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - (a[0] + t * dx), y - (a[1] + t * dy))


def brush_color(x, y):
    """Colour of the brush or stroke at (x, y), or None."""
    if segment_distance(x, y, STROKE_START, STROKE_END) <= STROKE_HALF_WIDTH:
        return VERMILION

    ax, ay = END[0] - TIP[0], END[1] - TIP[1]
    length = math.hypot(ax, ay)
    ux, uy = ax / length, ay / length
    t = ((x - TIP[0]) * ux + (y - TIP[1]) * uy) / length  # 0 at the tip, 1 at the end
    d = abs((x - TIP[0]) * -uy + (y - TIP[1]) * ux)  # distance from the brush's axis
    if t < 0.0 or t > 1.0:
        return None

    if t < TIP_LENGTH:
        # The hair: a teardrop that comes to a point at the tip.
        share = t / TIP_LENGTH
        if d <= TIP_HALF_WIDTH * math.sqrt(share):
            return VERMILION
        return None
    if t < TIP_LENGTH + FERRULE_LENGTH:
        return CREAM if d <= FERRULE_HALF_WIDTH else None
    end_round = (1.0 - t) * length
    if d <= HANDLE_HALF_WIDTH and (end_round >= HANDLE_HALF_WIDTH or
                                   math.hypot(d, HANDLE_HALF_WIDTH - end_round) <=
                                   HANDLE_HALF_WIDTH):
        return MARIGOLD
    return None


def sample(x, y):
    """RGBA at (x, y) in tile units 0..1."""
    if not in_round_rect(x, y, 0.0, 0.0, 1.0, 1.0, TILE_RADIUS):
        return (0, 0, 0, 0)
    color = brush_color(x, y) or NAVY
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

    path = pathlib.Path(__file__).resolve().parent.parent / "assets" / "fude.ico"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(data)
    print(f"wrote {path} ({len(data)} bytes)")

    preview = pathlib.Path(__file__).resolve().parent.parent / "obj" / "icon_preview.png"
    preview.parent.mkdir(exist_ok=True)
    preview.write_bytes(images[-1])


if __name__ == "__main__":
    main()

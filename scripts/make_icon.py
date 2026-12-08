#!/usr/bin/env python3
"""XSEmu Reloaded: build assets/logo/XSEmu.ico from the app mark (assets/logo/xsemu-mark.svg).

The mark is plain geometry, so it is drawn here with the standard library alone (no image package):
a rounded square, an S of two bars and two half circles stroked 3 units wide with butt ends, and a
small rounded square, all on the SVG's 24x24 grid. Each pixel is the average of a grid of samples.
The icon holds PNG images at 16, 20, 24, 32, 48, 64, 128 and 256 pixels, as Windows expects.
It also writes assets/logo/xsemu-discord-512.png, the 512x512 image a player uploads as the "logo"
art asset of their Discord application (Settings > While playing > Discord).

    python scripts/make_icon.py            # writes assets/logo/XSEmu.ico
    python scripts/make_icon.py --check    # exit 1 if the .ico is not what this script makes
"""

from __future__ import annotations

import argparse
import math
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ICO = ROOT / "assets" / "logo" / "XSEmu.ico"
SIZES = (16, 20, 24, 32, 48, 64, 128, 256)
DISCORD_PNG = ROOT / "assets" / "logo" / "xsemu-discord-512.png"
DISCORD_SIZE = 512

# the colours of xsemu-mark.svg
BACK = (0xC8, 0x1E, 0x2B)
FORE = (0xFF, 0xFF, 0xFF)

HALF = 1.5  # half the stroke width


def in_round_rect(x: float, y: float, rx: float, ry: float, w: float, h: float, r: float) -> bool:
    if x < rx or y < ry or x > rx + w or y > ry + h:
        return False
    cx = min(max(x, rx + r), rx + w - r)
    cy = min(max(y, ry + r), ry + h - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def near_hbar(x: float, y: float, x0: float, x1: float, yy: float) -> bool:
    # a horizontal segment with butt ends
    return min(x0, x1) <= x <= max(x0, x1) and abs(y - yy) <= HALF


def near_half_circle(x: float, y: float, cx: float, cy: float, r: float, left: bool) -> bool:
    if (x > cx) if left else (x < cx):
        return False
    return abs(math.hypot(x - cx, y - cy) - r) <= HALF


def in_stroke(x: float, y: float) -> bool:
    # M16.5 7 H9.6 A2.5 2.5 0 0 0 9.6 12 H14.4 A2.5 2.5 0 0 1 14.4 17 H10.5
    return (near_hbar(x, y, 16.5, 9.6, 7) or near_half_circle(x, y, 9.6, 9.5, 2.5, True)
            or near_hbar(x, y, 9.6, 14.4, 12) or near_half_circle(x, y, 14.4, 14.5, 2.5, False)
            or near_hbar(x, y, 14.4, 10.5, 17))


def sample(x: float, y: float) -> tuple[float, float, float, float]:
    """Premultiplied RGBA (0..1) of the mark at a point of the 24x24 grid."""
    if not in_round_rect(x, y, 0, 0, 24, 24, 6.5):
        return (0.0, 0.0, 0.0, 0.0)
    fore = in_stroke(x, y) or in_round_rect(x, y, 5.5, 15.5, 3, 3, 0.6)
    c = FORE if fore else BACK
    return (c[0] / 255, c[1] / 255, c[2] / 255, 1.0)


def render(size: int) -> bytes:
    grid = 8 if size <= 48 else 4 if size <= 128 else 3
    scale = 24 / size
    rows = bytearray()
    for py in range(size):
        rows.append(0)  # PNG filter: none
        for px in range(size):
            r = g = b = a = 0.0
            for sy in range(grid):
                for sx in range(grid):
                    s = sample((px + (sx + 0.5) / grid) * scale, (py + (sy + 0.5) / grid) * scale)
                    r += s[0]; g += s[1]; b += s[2]; a += s[3]
            n = grid * grid
            a /= n
            if a <= 0:
                rows += b"\0\0\0\0"
                continue
            rows += bytes((round(r / n / a * 255), round(g / n / a * 255), round(b / n / a * 255), round(a * 255)))
    return png(size, bytes(rows))


def png(size: int, raw: bytes) -> bytes:
    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)  # 8-bit RGBA
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def ico(images: list[tuple[int, bytes]]) -> bytes:
    out = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    body = b""
    for size, data in images:
        dim = 0 if size >= 256 else size
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset + len(body))
        body += data
    return out + body


def build() -> bytes:
    return ico([(size, render(size)) for size in SIZES])


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="exit 1 if the .ico is out of date")
    args = parser.parse_args(argv)
    data = build()
    discord = render(DISCORD_SIZE)
    if args.check:
        for path, want in ((ICO, data), (DISCORD_PNG, discord)):
            if not path.is_file() or path.read_bytes() != want:
                print(f"{path.relative_to(ROOT)} is not what scripts/make_icon.py makes; run it")
                return 1
        return 0
    ICO.write_bytes(data)
    print(f"wrote {ICO.relative_to(ROOT)} ({len(data)} bytes, sizes {', '.join(map(str, SIZES))})")
    DISCORD_PNG.write_bytes(discord)
    print(f"wrote {DISCORD_PNG.relative_to(ROOT)} ({len(discord)} bytes, {DISCORD_SIZE}x{DISCORD_SIZE})")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

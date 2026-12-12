"""Draw the editor's icons: a knob on the dark panel colour, as an SVG and as PNGs.

    python3 tools/make_icons.py        # writes editor/icons/

Standard library only. The PNGs are drawn by a small rasteriser (3 x 3 samples a pixel), so they do
not depend on any converter being installed. Run it again only when the design changes: the output
is checked in.
"""

import math
import struct
import zlib
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "editor/icons"
BG, CAP, CAP_EDGE, TRACK = (11, 13, 16), (27, 31, 37), (58, 65, 75), (43, 48, 56)
CYAN, AMBER = (67, 181, 255), (247, 154, 44)

SVG = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512">
<rect width="512" height="512" rx="96" fill="#0b0d10"/>
<g transform="translate(256 256)" fill="none" stroke-linecap="round">
<circle r="150" stroke="#2b3038" stroke-width="34" stroke-dasharray="706 942" transform="rotate(135)"/>
<circle r="150" stroke="#43b5ff" stroke-width="34" stroke-dasharray="470 942" transform="rotate(135)"/>
<circle r="104" fill="#1b1f25" stroke="#3a414b" stroke-width="8"/>
<line x1="0" y1="-30" x2="0" y2="-92" stroke="#f79a2c" stroke-width="18" transform="rotate(45)"/>
</g></svg>
"""


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def arc_dist(x, y, r, a0, a1):
    """Distance to an arc of radius r from angle a0 to a1 (degrees, clockwise from the top)."""
    ang = math.degrees(math.atan2(x, -y)) % 360
    rel = (ang - a0) % 360
    if rel <= (a1 - a0) % 360 or a1 == a0:
        return abs(math.hypot(x, y) - r)
    ends = []
    for a in (a0, a1):
        ex, ey = r * math.sin(math.radians(a)), -r * math.cos(math.radians(a))
        ends.append(math.hypot(x - ex, y - ey))
    return min(ends)


def pixel(x, y, size, full_bleed, scale):
    """Colour at a point, x and y in 0..1; None where transparent."""
    if not full_bleed:
        r = 96 / 512
        cx, cy = min(max(x, r), 1 - r), min(max(y, r), 1 - r)
        if math.hypot(x - cx, y - cy) > r:
            return None
    u, v = (x - 0.5) * 512 / scale, (y - 0.5) * 512 / scale
    col = BG
    # track: 270 degrees from 225 (bottom left) round to 135 (bottom right), clockwise over the top;
    # the value arc is the first 180 of them, and the pointer stands at its end (45 degrees)
    if arc_dist(u, v, 150, 225, 135) <= 17:
        col = TRACK
    if arc_dist(u, v, 150, 225, 45) <= 17:
        col = CYAN
    d = math.hypot(u, v)
    if d <= 104:
        col = CAP_EDGE if d > 100 else CAP
    a = math.radians(45)
    px, py = u * math.cos(a) + v * math.sin(a), -u * math.sin(a) + v * math.cos(a)
    if seg_dist(px, py, 0, -30, 0, -92) <= 9:
        col = AMBER
    return col


def png(path, size, full_bleed=False, scale=1.0, opaque=False):
    """Writes an RGBA picture; with opaque, an RGB one (an iOS app icon has no alpha channel)."""
    rows = []
    n = 3
    for j in range(size):
        row = bytearray([0])
        for i in range(size):
            acc, cov = [0, 0, 0], 0
            for sj in range(n):
                for si in range(n):
                    c = pixel(
                        (i + (si + 0.5) / n) / size,
                        (j + (sj + 0.5) / n) / size,
                        size,
                        full_bleed,
                        scale,
                    )
                    if c:
                        cov += 1
                        acc = [a + b for a, b in zip(acc, c)]
            px = (
                [acc[0] // cov, acc[1] // cov, acc[2] // cov, 255 * cov // (n * n)]
                if cov
                else [0, 0, 0, 0]
            )
            row += bytes(px[:3] if opaque else px)
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(
            b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2 if opaque else 6, 0, 0, 0)
        )
        + chunk(b"IDAT", zlib.compress(raw, 9))
        + chunk(b"IEND", b"")
    )
    print("wrote", path.relative_to(OUT.parent.parent), f"{size}x{size}")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "icon.svg").write_text(SVG)
    png(OUT / "icon-192.png", 192)
    png(OUT / "icon-512.png", 512)
    png(OUT / "apple-touch-icon.png", 180, full_bleed=True)
    png(OUT / "icon-maskable-512.png", 512, full_bleed=True, scale=1.35)
    # the iOS app: the sizes the home screen asks for (iPhone 60 pt at 2x and 3x, iPad 76 pt at 2x, iPad Pro 83.5 pt at 2x)
    ios = OUT.parent.parent / "ios/App/icons"
    ios.mkdir(parents=True, exist_ok=True)
    for px in (120, 152, 167, 180):
        png(ios / f"AppIcon-{px}.png", px, full_bleed=True, opaque=True)

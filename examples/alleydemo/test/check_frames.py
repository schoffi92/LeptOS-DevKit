#!/usr/bin/env python3
"""check_frames.py DIR - checks the frames host_alleydemo wrote at 640x360
(5, 15, 25 seconds into each of the four levels): that each level looks as it should.
PNGs as png_save writes them: 8-bit RGB, one IDAT, filter 0 on each row."""
import struct, sys, zlib, os

def load(path):
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    pos, idat, w, h = 8, b"", 0, 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h = struct.unpack(">II", body[:8])
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    raw = zlib.decompress(idat)
    stride = w * 3 + 1
    rows = [raw[y * stride + 1:(y + 1) * stride] for y in range(h)]
    return w, h, rows

def px(rows, x, y):
    r = rows[y]
    return r[x * 3], r[x * 3 + 1], r[x * 3 + 2]

failed = 0
def check(name, ok, detail=""):
    global failed
    print(("PASS " if ok else "FAIL ") + name + (f" ({detail})" if detail and not ok else ""))
    failed += not ok

d = sys.argv[1]
for t in (5, 15, 25, 35, 45, 55, 65, 75, 85, 95, 105, 115):
    w, h, rows = load(os.path.join(d, "alley-%05.1f.png" % t))
    pixels = [px(rows, x, y) for y in range(0, h, 3) for x in range(0, w, 3)]
    lum = [sum(p) / 3 for p in pixels]
    mean = sum(lum) / len(lum)
    spread = (sum((l - mean) ** 2 for l in lum) / len(lum)) ** 0.5
    check(f"{t:2d} s: a picture, not one colour", spread > 8, f"spread {spread:.1f}")
    sat = [max(p) - min(p) for p in pixels]
    if t < 30:
        # Night: dark, but for warm lamps and a few bright lights.
        warm = sum(1 for p in pixels if p[0] > p[2] + 30 and p[0] > 60) / len(pixels)
        bright = sum(1 for p in pixels if max(p) > 180) / len(pixels)
        check(f"{t:2d} s: night, lit by warm lamps", mean < 30 and warm > 0.002 and bright > 0.0001,
              f"mean {mean:.1f}, warm {warm:.4f}, bright {bright:.4f}")
    elif t < 60:
        # Drawn at a quarter of the pixels (360 / 2): pixels come in pairs.
        same = total = 0
        for y in range(h // 4, h * 3 // 4):
            for x in range(0, w - 1, 2):
                total += 1
                same += px(rows, x, y) == px(rows, x + 1, y)
        check(f"{t:2d} s: retro pixels are 2x2 blocks", same > total * 0.97,
              f"{same} of {total} pairs")
    elif t < 90:
        msat = sum(sat) / len(sat)
        check(f"{t:2d} s: the wonderland is colourful", msat > 40, f"saturation {msat:.1f}")
    else:
        # Late sun: warm light, red over blue across the picture.
        warm = sum(p[0] - p[2] for p in pixels) / len(pixels)
        check(f"{t:3d} s: the lane is in warm light", warm > 25, f"red - blue {warm:.1f}")
sys.exit(1 if failed else 0)

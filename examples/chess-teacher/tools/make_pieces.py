#!/usr/bin/env python3
"""Make assets/pieces/*.png from the chess symbols of the DejaVu Sans font.

LeptOS's text drawing leaves these symbols out, so the app has them as
pictures. Needs Pillow and DejaVuSans.ttf (sim/linux/root/usr/share/font has
it); run it only to change the pictures, which are kept in the repository.

    python3 tools/make_pieces.py DejaVuSans.ttf [outdir]
"""
import os
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFont

SIZE, BIG = 64, 512
font = ImageFont.truetype(sys.argv[1], 500)
out = sys.argv[2] if len(sys.argv) > 2 else "assets/pieces"
os.makedirs(out, exist_ok=True)


def mask(ch):
    m = Image.new("L", (900, 900), 0)
    ImageDraw.Draw(m).text((200, 100), ch, 255, font=font)
    return m


for i, name in enumerate("KQRBNP"):
    lines, solid = mask(chr(0x2654 + i)), mask(chr(0x265A + i))
    both = ImageChops.lighter(lines, solid)
    # The whole shape: everything the outside does not reach.
    walls = both.point(lambda v: 255 if v > 100 else 0)
    ImageDraw.floodfill(walls, (0, 0), 128)
    shape = ImageChops.lighter(walls.point(lambda v: 0 if v == 128 else 255), both)
    x0, y0, x1, y1 = shape.getbbox()
    # All pieces stand on one line, at the font's own proportions.
    left, top = (x0 + x1 - BIG) // 2, y1 - BIG + 40
    box = (left, top, left + BIG, top + BIG)
    lines, solid, shape = (m.crop(box) for m in (lines, solid, shape))
    for c, fill, ink, m in ("w", (255, 253, 244), (25, 22, 20), lines), ("b", (225, 218, 205), (30, 27, 26), solid):
        im = Image.new("RGBA", (BIG, BIG), ink + (0,))
        im.paste(fill + (255,), (0, 0), shape)
        im.paste(ink + (255,), (0, 0), m)
        im.resize((SIZE, SIZE), Image.LANCZOS).save(os.path.join(out, c + name + ".png"), optimize=True)

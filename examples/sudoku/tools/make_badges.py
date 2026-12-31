#!/usr/bin/env python3
"""make_badges.py: the achievements' badges, assets/badges/*.png (needs Pillow
and DejaVu Sans Bold). Run it in the game's folder after a change here:
python3 tools/make_badges.py FONT.ttf"""
import sys
from PIL import Image, ImageDraw, ImageFont

BIG = 256                                  # drawn large, then made 64 x 64
GOLD, BLUE, GREEN, RED, VIOLET, NIGHT, GREY = "#e0a526", "#2a6fdb", "#2f9e5f", "#cf4040", "#8250c4", "#27335a", "#8791a3"
BADGES = {
    "first": (GREEN, "1"), "mini_minute": (BLUE, "6"), "medium": (BLUE, "M"), "hard": (RED, "H"),
    "flawless": (GOLD, "check"), "by_heart": (VIOLET, "heart"), "quick": (GREEN, "clock"), "express": (BLUE, "clock"),
    "lightning": (RED, "bolt"), "century": (GOLD, "100"), "week": (VIOLET, "7"), "top_ten": (GOLD, "10"),
    "couch": (NIGHT, "pad"), "night_owl": (NIGHT, "moon"), "second_thoughts": (VIOLET, "back"), "locked": (GREY, "lock"),
}


def rounded(d, box, r, fill):              # (older Pillows have no such call)
    x0, y0, x1, y1 = box
    d.rectangle((x0 + r, y0, x1 - r, y1), fill=fill)
    d.rectangle((x0, y0 + r, x1, y1 - r), fill=fill)
    for x in (x0, x1 - 2 * r):
        for y in (y0, y1 - 2 * r):
            d.ellipse((x, y, x + 2 * r, y + 2 * r), fill=fill)


def draw(color, sign, font):
    im = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    rounded(d, (8, 8, 247, 247), 44, "#ffffff")
    rounded(d, (16, 16, 239, 239), 36, color)
    for i in (1, 2):                       # a faint grid behind the sign
        for box in ((8 + i * 80 - 2, 16, 8 + i * 80 + 2, 240), (16, 8 + i * 80 - 2, 240, 8 + i * 80 + 2)):
            shade = Image.new("RGBA", im.size, (0, 0, 0, 0))
            ImageDraw.Draw(shade).rectangle(box, fill=(255, 255, 255, 60))
            im.alpha_composite(shade)
    d, w = ImageDraw.Draw(im), "#ffffff"
    if sign == "check":
        d.line((66, 132, 112, 180, 192, 80), fill=w, width=30, joint="curve")
    elif sign == "heart":
        d.ellipse((58, 70, 134, 146), fill=w)
        d.ellipse((122, 70, 198, 146), fill=w)
        d.polygon((64, 124, 192, 124, 128, 202), fill=w)
    elif sign == "clock":
        d.ellipse((56, 56, 200, 200), outline=w, width=18)
        d.line((128, 84, 128, 128, 160, 150), fill=w, width=16, joint="curve")
    elif sign == "bolt":
        d.polygon((146, 44, 76, 142, 120, 142, 104, 212, 180, 108, 134, 108), fill=w)
    elif sign == "pad":
        rounded(d, (44, 88, 212, 176), 44, w)
        d.rectangle((74, 124, 110, 136), fill=color)
        d.rectangle((86, 112, 98, 148), fill=color)
        d.ellipse((150, 132, 168, 150), fill=color)
        d.ellipse((170, 112, 188, 130), fill=color)
    elif sign == "moon":
        d.ellipse((60, 56, 196, 192), fill=w)
        d.ellipse((100, 40, 220, 160), fill=color)
    elif sign == "back":
        d.arc((68, 72, 192, 196), 200, 110, fill=w, width=22)
        d.polygon((40, 118, 108, 118, 72, 66), fill=w)
    elif sign == "lock":
        d.arc((88, 50, 168, 150), 180, 360, fill=w, width=20)
        rounded(d, (68, 112, 188, 204), 14, w)
    else:
        f = ImageFont.truetype(font, 104 if len(sign) == 3 else 136 if len(sign) == 2 else 168)
        x0, y0, x1, y1 = f.getmask(sign).getbbox()  # the ink alone
        ox, oy = f.getoffset(sign) if hasattr(f, "getoffset") else f.getbbox(sign)[:2]
        d.text((128 - (x1 - x0) / 2 - ox, 128 - (y1 - y0) / 2 - oy), sign, font=f, fill=w)
    return im.resize((64, 64), Image.LANCZOS)


for name, (color, sign) in BADGES.items():
    draw(color, sign, sys.argv[1]).save("assets/badges/%s.png" % name, optimize=True)

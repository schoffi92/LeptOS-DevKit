#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Draw a pedal's face.png from its pedal.json (needs Pillow).

    make_face.py PEDAL_FOLDER [preview.png]

The face is what does not move: the box, the labels, the places for the
controls. SACL draws knobs, switches and lights over it; preview.png shows
how that looks.
"""
import json, os, sys
from PIL import Image, ImageDraw, ImageFont

folder = sys.argv[1]
pedal = json.load(open(os.path.join(folder, "pedal.json"), encoding="utf-8"))
S = 3                                   # drawn larger, then made smaller
w, h = pedal["size"]
im = Image.new("RGBA", (w * S, h * S))
d = ImageDraw.Draw(im)


def font(size):
    for name in ("DejaVuSans-Bold.ttf", "arialbd.ttf"):
        try:
            return ImageFont.truetype(name, size * S)
        except OSError:
            pass
    sys.exit("make_face.py: needs DejaVu Sans Bold or Arial Bold")


def box(x0, y0, x1, y1, r, fill):
    x0, y0, x1, y1, r = (v * S for v in (x0, y0, x1, y1, r))
    d.rectangle((x0 + r, y0, x1 - r, y1), fill=fill)
    d.rectangle((x0, y0 + r, x1, y1 - r), fill=fill)
    for cx, cy in ((x0 + r, y0 + r), (x1 - r, y0 + r), (x0 + r, y1 - r), (x1 - r, y1 - r)):
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=fill)


def dot(x, y, r, fill):
    d.ellipse(((x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S), fill=fill)


def text(x, y, s, size, fill):
    f = font(size)
    tw, th = d.textsize(s, font=f) if hasattr(d, "textsize") else d.textbbox((0, 0), s, font=f)[2:]
    d.text((x * S - tw / 2, y * S - th / 2), s, font=f, fill=fill)


def save(path):
    im.resize((w, h), Image.LANCZOS).save(path, optimize=True)


def shade(colour, by):
    return "#%02x%02x%02x" % tuple(min(255, int(int(colour[i:i + 2], 16) * by)) for i in (1, 3, 5))


base = pedal.get("colour", "#24506f")
hole = shade(base, .35)
box(0, 0, w, h, 22, shade(base, .6))
box(5, 5, w - 5, h - 5, 18, base)
for x, y in ((17, 17), (w - 17, 17), (17, h - 17), (w - 17, h - 17)):
    dot(x, y, 5, "#9fb3c0")
text(w / 2, 26, pedal["name"].upper(), 14, "#f2f6f8")
if pedal.get("test_tool"):
    text(w / 2, 48, "TEST TOOL - BREAKS ON PURPOSE", 10, "#ffd34d")
slots = [c for c in pedal["controls"] if c.get("sets", "")[:-1] == "looper.slot"]
for c in slots:
    x = c["at"][0]
    box(x - 56, 72, x + 56, 325, 10, shade(base, .78))
for c in pedal["controls"]:
    x, y = c["at"]
    t = c["type"]
    if t in ("meter", "display", "entry"):
        mw, mh = c["size"]
        box(x - mw / 2, y - mh / 2, x + mw / 2, y + mh / 2, 4, hole)
        if c.get("centre"):
            for i in range(-5, 6):
                tick = 5 if i % 5 else 9
                box(x + i * (mw - 8) / 10 - .5, y - mh / 2 - tick - 2, x + i * (mw - 8) / 10 + .5, y - mh / 2 - 2, 0, "#dfe6ea")
        if "label" in c:
            text(x, y + mh / 2 + 11, c["label"], 10, "#dfe6ea")
    elif t == "slider":
        sw, sh = c["size"]
        for i in range(-3, 4):
            box(x - sw / 2, y + i * (sh - 20) / 6 - .5, x + sw / 2, y + i * (sh - 20) / 6 + .5, 0, shade(base, 1.4))
        box(x - 3, y - sh / 2, x + 3, y + sh / 2, 3, hole)
        text(x, y + sh / 2 + 14, c["label"], 10, "#dfe6ea")
    elif t == "light":
        dot(x, y, 8, hole)
        if "label" in c:
            text(x, y + 28, c["label"], 10, "#dfe6ea")
    elif t == "knob":
        dot(x, y - 6, 21, hole)
        text(x, y + 25, c["label"], 10, "#dfe6ea")
    elif t == "switch":
        box(x - 46, y - 18, x + 46, y + 18, 8, hole)
        text(x, y + 28, ("Slot " if c in slots else "") + c["label"], 10, "#dfe6ea")
    elif t in ("button", "file", "save"):
        half = 25 if slots else 40
        box(x - half, y - 13, x + half, y + 13, 6, hole)
    elif t == "number":
        box(x - 46, y - 18, x + 46, y + 18, 6, hole)
        text(x, y + 28, c["label"], 10, "#dfe6ea")
save(os.path.join(folder, pedal["face"]))

if len(sys.argv) > 2:
    show = {"looper.slot1": 1, "looper.slot2": 1, "looper.slot3": 2}
    for c in pedal["controls"]:
        x, y = c["at"]
        t = c["type"]
        if t == "display":
            text(x, y, "A" if c["value"].endswith("note") else "2", 44 if c["size"][0] > 60 else 30, "#7fd0ff")
        elif t == "entry":
            text(x, y, "Guitar.wav" if "files" in c else "Guitar", 14, "#ffffff")
        elif c.get("centre"):
            box(x - 3, y - 6, x + 5, y + 6, 2, "#7fd0ff")
        elif t == "meter":
            mw, mh = c["size"]
            box(x - mw / 2 + 2, y - mh / 2 + 2, x - mw / 2 + mw * .62, y + mh / 2 - 2, 3, "#7fd0ff")
        elif t == "slider":
            v = {"63": .3, "125": .5, "250": .2, "500": -.25, "1k": -.4, "2k": 0, "4k": .35, "8k": .45}.get(c["label"], 0)
            ky = y - v * (c["size"][1] - 20) / 2
            box(x - 13, ky - 8, x + 13, ky + 8, 3, "#d9dee2")
            box(x - 13, ky - 1, x + 13, ky + 1, 0, hole)
        elif t == "light":
            dot(x, y, 6, c.get("colour", "#ffd34d") if c["value"][-1] in "123" or c["value"].endswith(("intune", "sending")) else shade(base, .5))
        elif t == "knob":
            dot(x, y - 6, 18, "#d9dee2")
            dot(x + 7, y - 15, 3, hole)
        elif t == "switch":
            v = show.get(c["sets"], {"forward.forward": 1, "forward.to": 2, "octave.octave": 3}.get(c["sets"], 0))
            box(x - 43, y - 15, x + 43, y + 15, 7, c["colours"][v])
            text(x, y, c["choices"][v], 11, "#ffffff")
        elif t in ("button", "file", "save"):
            half = 23 if slots else 38
            box(x - half, y - 11, x + half, y + 11, 5, "#8a97a1")
            text(x, y, c["label"], 10, "#101c26")
        elif t == "number":
            text(x, y, "7.5 s" if slots else "110.1" if c["label"] == "Hz" else "-12.0", 13, "#7fd0ff")
    save(sys.argv[2])

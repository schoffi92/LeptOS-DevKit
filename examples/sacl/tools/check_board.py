#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""check_board.py BOARD.saclboard... - is it a pedalboard, of the pedals in
pedals/? The effects must be built for this machine (../build.sh)."""
import ctypes
import glob
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SYSTEM = subprocess.run(["sh", HERE + "/tools/system.sh"], stdout=subprocess.PIPE, universal_newlines=True).stdout.strip()
WHOLE, TRIGGER, OUTPUT, FILE, SAVE, TEXT, LIVE = 1, 4, 8, 16, 32, 64, 128


class Param(ctypes.Structure):
    _fields_ = [("id", ctypes.c_char_p), ("name", ctypes.c_char_p), ("unit", ctypes.c_char_p),
                ("min", ctypes.c_float), ("max", ctypes.c_float), ("def_", ctypes.c_float),
                ("flags", ctypes.c_uint32), ("choices", ctypes.POINTER(ctypes.c_char_p))]


class Effect(ctypes.Structure):
    _fields_ = [("api", ctypes.c_uint32), ("id", ctypes.c_char_p), ("name", ctypes.c_char_p),
                ("params", ctypes.POINTER(Param)), ("param_count", ctypes.c_uint32), ("calls", ctypes.c_void_p * 7), ("more", ctypes.c_void_p * 3),
                ("ports", ctypes.POINTER(ctypes.c_uint32 * 2))]


def ask(effect):
    entry = ctypes.CDLL("%s/build/%s/%s.so" % (HERE, SYSTEM, effect)).sacl_effect_entry
    entry.restype = ctypes.POINTER(Effect)
    fx = entry().contents
    return fx, {fx.params[i].id.decode(): fx.params[i] for i in range(fx.param_count)}


def number(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def wrong(p, v):
    """Why v is no setting for p, or None."""
    if p.flags & (TRIGGER | OUTPUT | SAVE):
        return "is not a setting"
    if p.flags & LIVE:
        return "is not kept: a board never starts it by itself"
    if p.flags & (TEXT | FILE):
        if not isinstance(v, str):
            return "is words"
        return "is too long" if p.flags & TEXT and len(v.encode()) > p.max else None
    if p.choices:
        names = [p.choices[i].decode() for i in range(int(p.max - p.min) + 1)]
        return None if v in names else "is one of: " + ", ".join(names)
    if not number(v) or not p.min <= v <= p.max:
        return "is a number from %g to %g" % (p.min, p.max)
    return "is a whole number" if p.flags & WHOLE and v != int(v) else None


def check(board, pedals):
    if not isinstance(board, dict) or board.get("format") != 1 or board.get("kind") != "board":
        return "not a board of format 1"
    if not isinstance(board.get("name"), str) or not isinstance(board.get("pedals"), list):
        return "a board has a name and pedals"
    outs = {"input": 1}     # what is there so far, and how many outputs
    for p in board["pedals"]:
        if not all(isinstance(p.get(k), str) for k in ("id", "pedal", "version")) or not isinstance(p.get("on"), bool):
            return "a pedal has id, pedal, version and on"
        if p["id"] in outs:
            return "two pedals are called " + p["id"] if p["id"] != "input" else "'input' is what comes in"
        if ":" in p["id"]:
            return "no colon in a name: " + p["id"]
        if p["pedal"] not in pedals:
            return "no such pedal: " + p["pedal"]
        chain = {c["id"]: c["effect"] for c in pedals[p["pedal"]]["chain"]}
        effects = [c["effect"] for c in pedals[p["pedal"]]["chain"]]
        ports = [ask(e)[0].ports for e in (effects[0], effects[-1])]
        ins, out = [x.contents[i] if x else 1 for i, x in enumerate(ports)]
        cables = p.get("in", [])
        if not isinstance(cables, list) or len(cables) > ins:
            return "%s: it has %d input%s" % (p["id"], ins, "s" * (ins > 1))
        for c in cables:
            if c is None:
                continue
            where, _, n = c.partition(":") if isinstance(c, str) else ("?", "", "")
            if where not in outs:
                return "%s: nothing before it is called %s" % (p["id"], where)
            if n and not (n.isdecimal() and 1 <= int(n) <= outs[where]):
                return "%s: %s has no output %s" % (p["id"], where, n)
        outs[p["id"]] = out
        for name, v in p.get("settings", {}).items():
            where, _, what = name.partition(".")
            have = ask(chain[where])[1] if where in chain else {}
            if what not in have:
                return "%s: no such setting: %s" % (p["id"], name)
            why = wrong(have[what], v)
            if why:
                return "%s: %s %s" % (p["id"], name, why)
    return None


if __name__ == "__main__":
    known = {}
    for f in glob.glob(HERE + "/pedals/*/pedal.json"):
        with open(f, encoding="utf-8") as o:
            d = json.load(o)
        known[d["id"]] = d
    bad = 0
    for f in sys.argv[1:]:
        with open(f, encoding="utf-8") as o:
            why = check(json.load(o), known)
        print("%s: %s" % (f, why or "good"))
        bad |= bool(why)
    sys.exit(bad)

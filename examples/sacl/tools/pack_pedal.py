#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Check a pedal and pack it: the effect (.saclfx) and the pedal (.saclpedal).

    pack_pedal.py PEDAL_FOLDER LICENCE_FILE SYSTEM=LIBRARY...

PEDAL_FOLDER has pedal.json, face.png, effect.json and the effect's source.
LIBRARY is the effect built for SYSTEM (linux-x86_64 and so on: system.sh).
The one for this system is needed, to compare the pedal with.
Both files are ZIP files. The same input gives the same bytes.
"""
import ctypes, io, json, os, re, struct, subprocess, sys, zipfile

folder, licence = sys.argv[1:3]
libraries = dict(a.split("=", 1) for a in sys.argv[3:])


def read(name):
    with open(name, "rb") as f:
        return f.read()


def stop(why):
    sys.exit("pack_pedal.py: " + why)


def pack(files):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in files:
            i = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            i.compress_type = zipfile.ZIP_DEFLATED
            i.create_system = 3
            i.external_attr = 0o644 << 16
            z.writestr(i, data)
    return out.getvalue()


class Param(ctypes.Structure):
    _fields_ = [("id", ctypes.c_char_p), ("name", ctypes.c_char_p), ("unit", ctypes.c_char_p),
                ("min", ctypes.c_float), ("max", ctypes.c_float), ("def_", ctypes.c_float),
                ("flags", ctypes.c_uint32), ("choices", ctypes.POINTER(ctypes.c_char_p))]


class Effect(ctypes.Structure):
    _fields_ = [("api", ctypes.c_uint32), ("id", ctypes.c_char_p), ("name", ctypes.c_char_p),
                ("params", ctypes.POINTER(Param)), ("param_count", ctypes.c_uint32)]


effect = json.loads(read(os.path.join(folder, "effect.json")))
pedal = json.loads(read(os.path.join(folder, "pedal.json")))

for system in libraries:
    if not re.fullmatch("[a-z0-9]+-[a-z0-9_]+", system):
        stop("no name of a system: " + system)

# The controls must be the effect's: it is asked.
here = subprocess.run(["sh", os.path.join(os.path.dirname(os.path.abspath(__file__)), "system.sh")],
                      stdout=subprocess.PIPE, universal_newlines=True).stdout.strip()
if here not in libraries:
    stop("the effect is not there for this system, " + here)
entry = ctypes.CDLL(os.path.abspath(libraries[here])).sacl_effect_entry
entry.restype = ctypes.POINTER(Effect)
fx = entry().contents
if fx.id.decode() != effect["id"] or fx.api != effect["api"]:
    stop("effect.json is not this effect's")
params = {fx.params[i].id.decode(): fx.params[i] for i in range(fx.param_count)}
chain = {c["id"]: c["effect"] for c in pedal["chain"]}

def param(name, shown):
    where, _, what = name.partition(".")
    if chain.get(where) != effect["id"] or what not in params:
        stop("no such parameter: " + name)
    p = params[what]
    if bool(p.flags & 8) != shown:
        stop(name + ": 'value' is for what the effect shows, 'sets' for the rest")
    return p

for c in pedal["controls"]:
    if ("sets" in c) == ("value" in c):
        stop("a control has either 'sets' or 'value': " + json.dumps(c))
    if "value" in c:
        if c["type"] == "display" and not param(c["value"], True).choices:
            stop(c["value"] + ": a display is for what has names")
        param(c["value"], True)
    elif isinstance(c["sets"], list):       # one knob, several settings
        if c["type"] != "knob" or not c["sets"] or not 0 <= c.get("start", -1) <= 1:
            stop("several settings need a knob with a 'start' from 0 to 1")
        for s in c["sets"]:
            p = param(s["set"], False)
            if p.flags & (4 | 16 | 32 | 64) or not all(p.min <= s[k] <= p.max for k in ("from", "to")):
                stop(s["set"] + ": from or to is outside its range, or it is a button")
    else:
        p = param(c["sets"], False)
        if (c["type"] == "button") != bool(p.flags & 4):
            stop(c["sets"] + ": buttons are for triggers, and triggers for buttons")
        if (c["type"] == "file") != bool(p.flags & 16) or (c["type"] == "save") != bool(p.flags & 32):
            stop(c["sets"] + ": 'file' and 'save' are for sound files, and they for them")
        if (c["type"] == "entry") != bool(p.flags & 64):
            stop(c["sets"] + ": 'entry' is for words, and words for it")
        if "choices" in c and [p.choices[i].decode() for i in range(int(p.max - p.min) + 1)] != c["choices"]:
            stop(c["sets"] + ": its choices have other names")

face = read(os.path.join(folder, pedal["face"]))
if face[:8] != b"\x89PNG\r\n\x1a\n" or list(struct.unpack(">II", face[16:24])) != pedal["size"]:
    stop("face.png is not a PNG of the size in pedal.json")

source = effect["source"]
text = read(licence)
saclfx = pack([("effect.json", read(os.path.join(folder, "effect.json")))] +
              [("lib/%s.so" % system, read(libraries[system])) for system in sorted(libraries)] +
              [(source, read(os.path.join(folder, os.path.basename(source)))),
               ("LICENSE", text)])
saclpedal = pack([("pedal.json", read(os.path.join(folder, "pedal.json"))),
                  (pedal["face"], face),
                  ("effects/%s.saclfx" % effect["id"], saclfx),
                  ("LICENSE", text)])
for name, data in ((effect["id"] + ".saclfx", saclfx), (pedal["id"] + ".saclpedal", saclpedal)):
    with open(os.path.join(folder, name), "wb") as f:
        f.write(data)
    print("%s: %d bytes" % (name, len(data)))

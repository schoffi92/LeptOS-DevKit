#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""host_packs.py SYSTEM LIBRARIES OUT PEDAL.saclpedal... - the same packs with
the effects in the folder LIBRARIES, for SYSTEM only, for the tests."""
import io, os, sys, zipfile


system, libraries, to = sys.argv[1:4]


def changed(data, new, more={}):
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(data)) as old, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name in old.namelist():
            if not name.startswith("lib/"):
                z.writestr(name, new(name, old.read(name)))
        for name in more:
            z.writestr(name, more[name])
    return out.getvalue()


def effect(name, data):
    if not name.endswith(".saclfx"):
        return data
    with open("%s/%s.so" % (libraries, os.path.basename(name)[:-7]), "rb") as f:
        return changed(data, lambda name, data: data, {"lib/%s.so" % system: f.read()})


for path in sys.argv[4:]:
    with open(path, "rb") as f:
        pedal = f.read()
    with open(os.path.join(to, os.path.basename(path)), "wb") as f:
        f.write(changed(pedal, effect))

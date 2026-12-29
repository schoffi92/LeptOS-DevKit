#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""host_packs.py HOST_SO_FOLDER OUT PEDAL.saclpedal... - the same packs with
the effects for this machine, for the tests."""
import io, os, sys, zipfile


def changed(data, new):
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(data)) as old, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name in old.namelist():
            z.writestr(name, new(name, old.read(name)))
    return out.getvalue()


def library(effect):
    with open("%s/%s.so" % (sys.argv[1], effect), "rb") as f:
        so = f.read()
    return lambda name, data: so if name == "effect.so" else data


for path in sys.argv[3:]:
    with open(path, "rb") as f:
        pedal = f.read()
    with open(os.path.join(sys.argv[2], os.path.basename(path)), "wb") as f:
        f.write(changed(pedal, lambda name, data: changed(data, library(os.path.basename(name)[:-7])) if name.endswith(".saclfx") else data))

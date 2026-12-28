#!/usr/bin/env python3
"""mkruntime.py DIR OUT.tar.gz - Vim's runtime files as the archive leptos.c
unpacks: ustar, only files, the same bytes each time. Prints its id."""
import gzip, hashlib, io, os, sys, tarfile

top, out = sys.argv[1:]
data = io.BytesIO()
with tarfile.open(fileobj=data, mode='w', format=tarfile.USTAR_FORMAT) as t:
    for d, dirs, files in sorted(os.walk(top)):
        for name in sorted(files):
            path = os.path.join(d, name)
            info = tarfile.TarInfo(os.path.relpath(path, top))
            info.size = os.path.getsize(path)
            with open(path, 'rb') as f:
                t.addfile(info, f)
with open(out, 'wb') as f:
    f.write(gzip.compress(data.getvalue(), 9, mtime=0))
print(hashlib.sha256(data.getvalue()).hexdigest()[:16])

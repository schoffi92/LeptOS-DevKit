#!/usr/bin/env python3
"""mkheaders.py OUT.tar.gz FOLDER=DIR... - clang's own headers and libc++'s as
the archive clang unpacks (LeptOSHeaders.cpp): ustar, only files, the same bytes
each time. FOLDER is where DIR's files go in it. Prints its id."""
import gzip, hashlib, io, os, sys, tarfile

data = io.BytesIO()
with tarfile.open(fileobj=data, mode='w', format=tarfile.USTAR_FORMAT) as t:
    for arg in sys.argv[2:]:
        to, top = arg.split('=', 1)
        for d, dirs, files in sorted(os.walk(top)):
            for name in sorted(files):
                path = os.path.join(d, name)
                info = tarfile.TarInfo(to + '/' + os.path.relpath(path, top))
                info.size = os.path.getsize(path)
                with open(path, 'rb') as f:
                    t.addfile(info, f)
with open(sys.argv[1], 'wb') as f:
    f.write(gzip.compress(data.getvalue(), 9, mtime=0))
print(hashlib.sha256(data.getvalue()).hexdigest()[:16])

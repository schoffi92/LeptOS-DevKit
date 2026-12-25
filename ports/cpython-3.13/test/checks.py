"""checks.py - what run_host_tests.sh asks of a Python laid out as the pack
is (bin/python3, lib/python313.zip), run with LeptOS's limit of 32 file
descriptors. Prints PASS or FAIL for each; exits with the number failed.

EXPECT_PREFIX: where the pack is (the folder holding bin/ and lib/).
"""

import errno
import os
import sys
import tempfile

fails = 0


def check(name, fn):
    """PASS if fn() returns None or True; FAIL with what it returned or raised."""
    global fails
    try:
        r = fn()
        ok, why = (r is None or r is True), repr(r)
    except Exception as e:                      # noqa: BLE001 - report anything
        ok, why = False, f"{type(e).__name__}: {e}"
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else f" ({why})"), flush=True)
    if not ok:
        fails += 1


prefix = os.environ["EXPECT_PREFIX"]
zippath = os.path.join(prefix, "lib", "python313.zip")
work = tempfile.mkdtemp()

# ---- Where things come from ---------------------------------------------------
check("sys.prefix is the pack", lambda: (sys.prefix, sys.exec_prefix) == (prefix, prefix)
      or (sys.prefix, sys.exec_prefix))
def from_zip():
    # json: os, site and the like are frozen into the binary.
    import json
    return json.__file__ == os.path.join(zippath, "json", "__init__.pyc") or json.__file__


check("the standard library is the zip", from_zip)


def traceback_names():
    import json
    return json.loads.__code__.co_filename == "/apps/python/lib/python313.zip/json/__init__.py" \
        or json.loads.__code__.co_filename


check("tracebacks name the module in the zip", traceback_names)
check("sys.platform", lambda: sys.platform == "linux" or sys.platform)
check("UTF-8 without a locale", lambda: (sys.getfilesystemencoding(), sys.flags.utf8_mode)
      == ("utf-8", 1) or (sys.getfilesystemencoding(), sys.flags.utf8_mode))


def user_site():
    import site
    import hello_leptos                          # run_host_tests.sh put it there
    return hello_leptos.where == "user site" and site.ENABLE_USER_SITE or site.USER_SITE


check("a module in ~/.local (the user site)", user_site)


# ---- Modules -------------------------------------------------------------------
def imports(names):
    def f():
        import importlib
        for n in names:
            importlib.import_module(n)
    return f


check("the standard library imports", imports([
    "argparse", "asyncio", "bz2", "concurrent.futures", "csv", "ctypes", "dataclasses",
    "datetime", "decimal", "email.message", "hashlib", "http.client", "http.server",
    "json", "logging.handlers", "lzma", "multiprocessing", "pathlib", "pickle", "re",
    "select", "shutil", "socket", "sqlite3", "statistics", "subprocess", "tarfile",
    "termios", "fcntl", "threading", "tomllib", "unicodedata", "unittest",
    "urllib.request", "uuid", "xml.etree.ElementTree", "zipfile", "zlib", "_leptos"]))


def not_there():
    # Modules LeptOS can't have (config.site): an ImportError, nothing worse.
    there = []
    for n in ("_ssl", "readline", "_tkinter", "mmap", "resource", "grp", "syslog",
              "_posixshmem", "_gdbm", "_hashlib"):
        try:
            __import__(n)
            there.append(n)
        except ImportError:
            pass
    return not there or there


check("what LeptOS can't have raises ImportError", not_there)


# ---- Compression, archives, hashes, sqlite -----------------------------------------
def compression():
    import bz2
    import lzma
    import zlib
    data = b"LeptOS " * 5000
    for m in (zlib, bz2, lzma):
        if m.decompress(m.compress(data)) != data:
            return m.__name__
    return True


check("zlib, bz2, lzma round trips", compression)


def archives():
    import tarfile
    import zipfile
    src = os.path.join(work, "src")
    os.mkdir(src)
    with open(os.path.join(src, "a.txt"), "w") as f:
        f.write("hello\n" * 100)
    for mode in ("w:gz", "w:bz2", "w:xz"):
        t = os.path.join(work, "t." + mode[2:])
        with tarfile.open(t, mode) as tf:
            tf.add(src, arcname="src")
        with tarfile.open(t) as tf:
            if tf.extractfile("src/a.txt").read() != b"hello\n" * 100:
                return mode
    for c in (zipfile.ZIP_DEFLATED, zipfile.ZIP_BZIP2, zipfile.ZIP_LZMA):
        z = os.path.join(work, f"z{c}.zip")
        with zipfile.ZipFile(z, "w", c) as zf:
            zf.write(os.path.join(src, "a.txt"), "a.txt")
        with zipfile.ZipFile(z) as zf:
            if zf.testzip() is not None:
                return c
    return True


check("tar (gz, bz2, xz) and zip (deflate, bzip2, lzma)", archives)


def hashes():
    import hashlib
    want = {
        "md5": "900150983cd24fb0d6963f7d28e17f72",
        "sha1": "a9993e364706816aba3e25717850c26c9cd0d89d",
        "sha256": "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "sha3_256": "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532",
        "blake2s": "508c5e8c327c14e2e1a72ba34eeb452f37458b209ed63a294d999b4c86675982",
    }
    got = {k: hashlib.new(k, b"abc").hexdigest() for k in want}
    return got == want or {k: v for k, v in got.items() if v != want[k]}


check("hashlib, without OpenSSL", hashes)


def sqlite():
    import sqlite3
    db = sqlite3.connect(os.path.join(work, "t.db"))
    db.execute("create virtual table docs using fts5(body)")
    db.executemany("insert into docs values (?)", [("the rain in the alley",), ("dusk run",)])
    db.commit()
    rows = db.execute("select body from docs where docs match 'alley'").fetchall()
    db.close()
    return rows == [("the rain in the alley",)] or rows


check("sqlite3, with FTS5 (ports/sqlite's flags)", sqlite)


def dbm_works():
    import dbm.dumb
    with dbm.dumb.open(os.path.join(work, "d"), "n") as d:
        d[b"k"] = b"v"
    with dbm.open(os.path.join(work, "d")) as d:
        return d[b"k"] == b"v"


check("dbm", dbm_works)


# ---- Time, names ---------------------------------------------------------------------
def clocks():
    import time
    bad = {}
    for c in ("time", "monotonic", "perf_counter", "process_time"):
        r = time.get_clock_info(c).resolution
        if not 0 < r <= 0.02:
            bad[c] = r
    return not bad or bad


check("time.get_clock_info: resolutions (clock_getres, _leptos.c)", clocks)


def hostname():
    import socket
    name = socket.gethostname()
    socket.getfqdn()
    import email.utils
    email.utils.make_msgid()
    return name == os.uname().nodename or (name, os.uname().nodename)


check("socket.gethostname is uname's nodename (_leptos.c)", hostname)


# ---- Processes, threads, files -------------------------------------------------------
def subprocesses():
    import subprocess
    r = subprocess.run([sys.executable, "-c", "import sys; print(sys.stdin.read().upper())"],
                       input="leptos", capture_output=True, text=True, check=True)
    return r.stdout.strip() == "LEPTOS" or r


check("subprocess, with pipes (fork and exec)", subprocesses)


def spawn():
    pid = os.posix_spawn(sys.executable, [sys.executable, "-c", "pass"], os.environ)
    if os.waitpid(pid, 0)[1] != 0:
        return "exit status"
    try:
        os.posix_spawn(sys.executable, [sys.executable, "-c", "pass"], os.environ,
                       scheduler=(0, os.sched_param(0)))
    except OSError as e:
        return e.errno == errno.ENOTSUP or e
    return "scheduler= worked"


check("os.posix_spawn; scheduler= is ENOTSUP (_leptos.c)", spawn)


def deep_threads():
    import threading
    sys.setrecursionlimit(6000)
    out = []

    def down(n):
        return 0 if n == 0 else 1 + down(n - 1)

    ts = [threading.Thread(target=lambda: out.append(down(5000))) for _ in range(6)]
    for t in ts:
        t.start()
    for t in ts:
        t.join()
    return out == [5000] * 6 or out


check("threads recurse 5000 deep (THREAD_STACK_SIZE)", deep_threads)


def pool():
    import multiprocessing
    ctx = multiprocessing.get_context("fork")
    with ctx.Pool(2) as p:
        r = p.map(abs, range(-4, 4))
    return r == [4, 3, 2, 1, 0, 1, 2, 3] or r


check("multiprocessing.Pool (fork)", pool)


def scandir_links():
    d = os.path.join(work, "links")
    os.mkdir(d)
    open(os.path.join(d, "file"), "w").close()
    os.symlink("file", os.path.join(d, "link"))
    got = {e.name: (e.is_symlink(), e.is_file()) for e in os.scandir(d)}
    return got == {"file": (False, True), "link": (True, True)} or got


check("os.scandir knows a symlink (no d_type)", scandir_links)


def echo_server():
    import asyncio

    async def main():
        async def handle(r, w):
            w.write((await r.readline()).upper())
            await w.drain()
            w.close()

        server = await asyncio.start_server(handle, "127.0.0.1", 0)
        port = server.sockets[0].getsockname()[1]
        r, w = await asyncio.open_connection("127.0.0.1", port)
        w.write(b"ping\n")
        line = await r.readline()
        w.close()
        server.close()
        await server.wait_closed()
        return line

    line = asyncio.run(main())
    return line == b"PING\n" or line


check("asyncio TCP over 127.0.0.1", echo_server)


def pairs():
    import _socket
    import socket
    if hasattr(_socket, "socketpair"):
        return "_socket.socketpair is there (it fails on LeptOS)"
    a, b = socket.socketpair()
    a.sendall(b"x")
    ok = b.recv(1) == b"x" and a.family == socket.AF_INET
    a.close()
    b.close()
    return ok


check("socket.socketpair is socket.py's, over TCP", pairs)


def manager():
    # On LeptOS over AF_INET (no AF_UNIX); here over AF_UNIX.
    import multiprocessing
    with multiprocessing.get_context("fork").Manager() as m:
        d = m.dict()
        d["k"] = 1
        return dict(d) == {"k": 1} or dict(d)


check("multiprocessing.Manager (AF_INET)", manager)


def ctypes_libc():
    import ctypes
    libc = ctypes.CDLL(None)
    arr = (ctypes.c_int * 5)(5, 1, 4, 2, 3)
    cmp = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int))
    libc.qsort(arr, 5, ctypes.sizeof(ctypes.c_int), cmp(lambda a, b: a[0] - b[0]))
    return list(arr) == [1, 2, 3, 4, 5] or list(arr)


check("ctypes: libc's qsort calling back (libffi)", ctypes_libc)

print(f"{fails} failed")
sys.exit(fails)

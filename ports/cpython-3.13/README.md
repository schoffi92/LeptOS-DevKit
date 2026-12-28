# CPython 3.13 for LeptOS

Python 3.13.18 with its standard library, cross-built with the devkit,
as a pack: `python.lapp`. Once the pack is installed, run it from a shell
as `/apps/python/bin/python3` (packs are not on `PATH`: only a program named
like its pack starts by its name alone), or from the
desktop, which opens the interactive interpreter in a Terminal.

```sh
./build.sh            # fetch, build: python.lapp (on Linux or WSL)
./build.sh clean
pkg install python.lapp
```

```sh
/apps/python/bin/python3                   # the interactive interpreter
/apps/python/bin/python3 script.py
/apps/python/bin/python3 -m http.server 8000
```

A script can start with `#!/apps/python/bin/python3`: LeptOS's `exec`
runs `#!` scripts.

`build.sh` needs curl, git, gcc, binutils and make. It builds a Python
for the build machine first (the same version, which a cross build
needs), then bzip2 and xz, then Python for LeptOS. It takes SQLite and
ncurses from `ports/sqlite` and `ports/ncurses`, and builds them if they
aren't built yet. On WSL, `BUILD=/tmp/cpython-build ./build.sh` builds in
WSL's own file system, several times faster than on a Windows drive.

## What is in it

The pack is 14 MB: `bin/python3` (9 MB, every extension module built in,
no shared objects) and `lib/python313.zip` (4 MB, the standard library).

- **The interactive interpreter** of 3.13, with colours, line editing,
  multi-line editing and history (`~/.python_history`), on `_curses`
  (ncurses). The terminal descriptions are built into the binary
  (ports/ncurses): TERM=ansi and leptos (LeptOS's Terminal), xterm,
  xterm-256color, vt100, vt220, linux, screen, screen-256color,
  tmux-256color and dumb.
  With another TERM it falls back to the basic interpreter, without
  editing.
- **Modules** built in: `sqlite3` (with FTS5, R*Tree and JSON, as
  ports/sqlite builds it), `ctypes` (LeptOS's libffi), `curses` and
  `curses.panel`, `zlib`, `bz2`, `lzma`, `dbm.ndbm` (libc's) and
  `dbm.dumb`, `decimal`, `hashlib` (md5, sha1, sha2, sha3, blake2, all
  built in), `xml.etree` and `pyexpat`, `socket`, `select`, `termios`,
  `fcntl`, `pwd`, `subprocess`, `multiprocessing`, `threading` and
  `asyncio`.
- **Your own packages**: the pack is read-only, so `site-packages` in it
  stays empty. Pure-Python packages go in
  `~/.local/lib/python3.13/site-packages` (the user site, on `sys.path`
  once the folder exists). There is no pip in the pack. On another
  machine, `pip install --target DIR pkg` fetches a package, and you copy
  DIR's contents there.

The standard library is compiled and has no sources: a traceback gives
the file (`/apps/python/lib/python313.zip/json/__init__.py`) and line,
but can't show the line's text.

## What is not in it

| Module | Why |
|---|---|
| `ssl` | LeptOS's `openssl/` is a client subset over Mbed TLS (no EVP, no server). So `urllib` and `http.client` speak `http:` but not `https:` |
| `hashlib` from OpenSSL | the same. The built-in algorithms above remain; `hashlib.pbkdf2_hmac` and `hashlib.scrypt`, which only OpenSSL gives, are not there |
| `mmap` | libc has no `msync`, and LeptOS maps a file only as a copy of it. Also gone: `multiprocessing.Value`, `Array`, `sharedctypes` and `shared_memory` (they use `mmap` or `shm_open`). Queues, pipes, locks, `Pool` and `Manager` work |
| `resource` | no `getrlimit`/`setrlimit` |
| `grp` | no `getgrent` (walking the groups). `pwd` works. `shutil.chown(group=...)`, `Path.group()` and `tarfile`'s group names do without it |
| `syslog`, `_gdbm`, `_posixshmem`, `readline`, `tkinter`, `turtle` | nothing on LeptOS to build them on. `readline`'s editing is the interpreter's own, above |
| `_uuid` | no libuuid: `uuid` works, in Python |
| `ensurepip`, `idlelib`, `test` | left out of the zip |

## How it differs

The build pretends to be Linux (3.13's `configure` knows no LeptOS):
`sys.platform` is `"linux"`. `config.site` corrects what is different,
`_leptos.c` adds what libc lacks, and `leptos.patch` changes six files.

| CPython wants | On LeptOS |
|---|---|
| an 8 MiB main stack (its C recursion limit is 10000) | `_leptos.c` defines `posix_stack_size` as 8 MiB (16 KiB otherwise); threads get 8 MiB too (`THREAD_STACK_SIZE`, config.site) |
| some 1024 file descriptors | 32 a process (docs/posix.md). The checks below run with 32; a program that keeps many files or sockets open at once runs out sooner than on Linux (`OSError: [Errno 24] Too many open files`) |
| `socketpair` (asyncio's event loop, `multiprocessing.Pipe()`) | it fails on LeptOS (no `AF_UNIX`): config.site says it's not there, and `socket.socketpair` is `socket.py`'s own, two TCP sockets on 127.0.0.1 |
| `AF_UNIX`, `AF_INET6` | not on LeptOS: IPv4 only (`--disable-ipv6`); `multiprocessing`'s listeners use `AF_INET` |
| `fork` | works (copy-on-write); a forked child doesn't inherit sockets. `subprocess` forks and execs; `multiprocessing` starts with `fork` |
| `clock_getres` (`time.get_clock_info`) | libc lacks it: `_leptos.c` measures the clock's step |
| `gethostname` (`socket.gethostname`, `getfqdn`, `email.utils.make_msgid`) | libc lacks it: `_leptos.c` gives `uname`'s node name |
| `os.posix_spawn(..., scheduler=...)` | no scheduling attributes: `OSError(ENOTSUP)` (`_leptos.c`). `os.posix_spawn` without it works |
| `readdir`'s `d_type` for `os.scandir` | it never says "symlink": config.site leaves it unused, and `DirEntry` calls `lstat` |
| `gettid` (`threading.get_native_id`) | no thread ids of the kernel's: not there (leptos.patch) |
| `timezone`, `daylight` (the `time` module) | newlib names them `_timezone`, `_daylight` (leptos.patch) |
| `clockid_t` as an `int` | newlib's is `unsigned long` (leptos.patch) |
| `<endian.h>`'s `le32toh` and the like (the HACL* hashes) | newlib has them in `<sys/endian.h>` (leptos.patch) |
| `getrlimit` (faulthandler turns off core dumps) | skipped (leptos.patch) |
| `_posixshmem` for `multiprocessing`'s resource tracker | imported only if it's there (leptos.patch) |
| `SSIZE_MAX`, `_POSIX_THREAD_ATTR_STACKSIZE` | LeptOS's headers lack them; config.site defines them |

The four functions in `_leptos.c` have libc's names. If libc gains one,
the program's own still wins (it is linked into the program), so nothing
breaks; then it can go.

## Files

| File | What it is |
|---|---|
| `build.sh` | fetches CPython, applies `leptos.patch`, builds the build machine's Python, bzip2 and xz, then Python for LeptOS, the zip and the pack |
| `config.site` | configure's answers for LeptOS, each with its reason |
| `Setup.local` | adds `_leptos`; lets you leave out modules you don't need, to make the binary smaller |
| `_leptos.c` | the stack size and the four functions libc lacks, in a builtin module |
| `leptos.patch` | the changes to CPython's sources (above) |
| `manifest.json` | the pack's manifest |
| `test/run_host_tests.sh`, `test/checks.py` | the tests |

## Tests

The simulator runs only Lua apps, so nothing here has run on LeptOS yet.
`test/run_host_tests.sh` checks two things.

- **The pack's `bin/python3`**: it starts through `/lib/ld.so`, needs only
  libc, libz, libffi and libintl, finds each of its imports among their
  exports, doesn't use `socketpair`, exports `posix_stack_size`,
  and has every module above built in. The pack holds what its manifest
  lists, and the zip holds compiled modules only.
- **The pack, run.** The same source, patch, `Setup.local` and
  `_leptos.c`, with config.site's answers about modules, `d_type` and
  `socketpair`, built for this machine. It runs in place of `bin/python3`
  in the unpacked pack, from the pack's own `lib/python313.zip`, with 32
  file descriptors at most. `test/checks.py` checks:
  - where `sys.prefix` and the standard library come from, and the user
    site;
  - imports, and an `ImportError` for each module LeptOS can't have;
  - compression and archives, hashes, sqlite3 with FTS5, dbm;
  - the clocks' resolutions, `gethostname`;
  - `subprocess` with pipes, `os.posix_spawn`, threads 5000 calls deep,
    `multiprocessing.Pool` and `Manager`;
  - `os.scandir` and symlinks, `socketpair`, an asyncio TCP server and
    client, `ctypes` calling back from libc's `qsort`.

  Then it starts the interactive interpreter on a terminal, works out
  6 * 7, and checks that the history is saved.

Of these 50 checks, all pass. `./run_host_tests.sh suite` adds CPython's
own tests of the parts LeptOS changes: `os`, `posix`, `time`, sockets,
signals, `subprocess`, threads, asyncio, the archives, `sqlite3`,
`ctypes` and the start-up paths. Of some 9,800 tests, all pass. It leaves
out the few that need what neither build has (`_testcapi`, `resource`,
`mmap`), `posix_spawn`'s `scheduler=`, and three socket tests that take
`socketpair`'s sockets for `AF_UNIX` ones where `AF_UNIX` exists (on this
machine; not on LeptOS).

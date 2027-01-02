# SQLite for LeptOS

SQLite 3.55.0, from its amalgamation (`sqlite3.c`, `shell.c`), built with
the devkit. You get two things:

- **The library** for programs of your own: `dist/include/sqlite3.h`,
  `dist/lib/libsqlite3.a`, `dist/lib/pkgconfig/sqlite3.pc`, or in the
  devkit itself with `./build.sh install`.
- **The `sqlite3` shell** as a pack: `sqlite3.lapp`. Once the pack is
  installed, run it from a shell as `sqlite3 file.db`,
  or from the desktop, which opens it in a
  Terminal.

```sh
./build.sh            # fetch, build: dist/ and sqlite3.lapp (on Linux or WSL)
./build.sh install    # and include/sqlite3.h, lib/libsqlite3.a, lib/pkgconfig/sqlite3.pc
./build.sh clean
pkg install sqlite3.lapp
```

A program of yours links it statically:

```sh
leptos-cc -o app app.c -Iports/sqlite/dist/include ports/sqlite/dist/lib/libsqlite3.a -lm
```

## For Lua apps

`build.sh` also makes `lsqlite.lapp`, a library pack with the Lua module
`lsqlite` (SQLite is inside it; the shell's pack is not needed):

```lua
local ok, lsqlite = pcall(require, "lsqlite")       -- optional: carry on without it
local db = assert(lsqlite.open(path))
db:exec("CREATE TABLE IF NOT EXISTS t (a INTEGER, b TEXT)")
db:run("INSERT INTO t VALUES (?, ?)", 1, "x")        -- rows changed, last rowid
for _, r in ipairs(db:rows("SELECT * FROM t WHERE a > ?", 0)) do print(r.a, r.b) end
db:close()
```

What SQLite refuses is `nil, message`. An app that cannot do without it names
it in its manifest: `"needs": [{ "lib": "lua/lsqlite.so" }]`. SQLite works in
a thread with a stack of its own, so the app needs no larger one.
`examples/chess-teacher` uses it, and has its tests (`tests/host/`,
`tests/leptos/`).

## What is in it

The usual SQL engine, with threads (`SQLITE_THREADSAFE=1`), and these
extras: FTS5 (full-text search), R*Tree and Geopoly, JSON (built in since
3.38), the math functions, `dbstat`, column metadata and STAT4.
Extensions load with `load_extension`: LeptOS has `dlopen`, so a
`leptos-cc -shared` object should load. That hasn't been tried.

## How it differs

| SQLite wants | On LeptOS |
|---|---|
| file locks for several connections | `fcntl` record locks, which LeptOS has: two processes on one database lock each other out as they should |
| `mmap` of the database (`PRAGMA mmap_size`) | off (`SQLITE_MAX_MMAP_SIZE=0`): LeptOS maps a file only as a copy of it |
| WAL's shared memory (the `-shm` file, mapped writable and shared) | none, for the same reason: use `PRAGMA locking_mode=EXCLUSIVE` before `PRAGMA journal_mode=WAL`, which keeps the WAL index in the process's own memory. Without it SQLite maps the `-shm` file shared and writable, which LeptOS refuses (`ENODEV`): expect a disk I/O error, and keep to the default rollback journal, which works. (Not tried on LeptOS.) |
| `mremap` | not used: gcc says `__linux__`, so the build says `HAVE_MREMAP=0` |
| `fchmod`, `fchown` on a new journal | `leptos.c`: they fail and SQLite goes on. A journal gets its mode from `open` and the umask, and its owner is whoever made it |
| `gethostname` (the shell's prompt) | `leptos.c`: `uname`'s node name |
| a main stack of some megabytes (the shell's parser recurses) | 16 KiB unless a program asks: the shell asks for 1 MiB (`posix_stack_size`). A program of yours that runs deep queries should ask too |

Nothing is patched: `build.sh` passes the flags, and `leptos.c` supplies
the three functions under other names (`-Dfchmod=sqlite_leptos_fchmod`
and so on), so they don't clash with the libc's if it gains them.

The shell has no line editing (no readline or editline): it reads lines
as the terminal gives them.

## Tests

On LeptOS 2027.1 itself the shell was installed, made a database file and
read it back; the Lua module was not tried there.
`test/run_host_tests.sh` builds the amalgamation on Linux or WSL with the
pack's flags and `leptos.c`, and tries the shell: tables and a
transaction, FTS5, JSON, the math functions, R*Tree, `integrity_check`,
a journal written without `fchmod`, a lock held by one process seen by
another, and WAL with exclusive locking. All of them pass.

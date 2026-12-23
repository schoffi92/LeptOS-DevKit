# libuv for LeptOS

libuv 1.53.0, the event loop under Node.js: TCP and UDP, timers, threads
and a thread pool, file operations, child processes, terminals, DNS.
`build.sh` builds it with the devkit's toolchain file (`cmake/leptos.cmake`):

- `dist/include` and `dist/lib/libuv.a` (and `dist/lib/pkgconfig/libuv.pc`):
  libuv for programs of yours. `./build.sh install` puts the same in the
  devkit (`include/uv.h`, `include/uv/`, `lib/libuv.a`), so `leptos-cc
  app.c -luv` finds it.
- `uv-tests.lapp`: libuv's own test suite, to run on LeptOS (below).

```sh
ports/libuv/build.sh             # a minute or two
ports/libuv/build.sh install     # and into the devkit
```

A program that uses libuv wants more than LeptOS's 16 KiB starting stack:

```c
const size_t posix_stack_size = 256 * 1024;
```

## How it differs from libuv on Linux

LeptOS is not Linux, though the devkit's compiler says it is: the build
undefines `__linux__` for libuv, and `uv.h` tests `__LeptOS__` first, so
programs and the library agree on the loop's layout.

- **The event loop is `poll(2)`** (libuv's portable backend, as on QNX and
  Haiku). LeptOS's `poll` waits on sockets in the network server, and looks
  at pipes and terminals every 20 ms: a pipe or a terminal is seen within
  20 ms, a socket at once.
- **Child processes**: `posix_spawn` only (there is no `fork`), with file
  actions and no attributes.
  - `cwd` is set by `chdir` in the parent around the spawn. For that
    moment, relative paths in the program's other threads see it.
  - No `SIGCHLD` comes, so while there are children the loop wakes every
    20 ms to ask `waitpid`, and calls their exit callbacks.
  - stdio pipes are pipes, one way each (LeptOS has no `socketpair`). A
    pipe asked for both ways (Node asks so for all three) goes into the
    child for stdin and out of it for the rest. No `ipc` pipes.
  - A file named without a slash is looked for on `$PATH`, then where
    LeptOS's `posix_spawnp` looks (`/bin/<name>`, `/apps/<name>/bin/<name>`).
  - Ignored stdio is `/dev/null`, or left closed where there is none.
  - `UV_PROCESS_SETUID`/`SETGID` give `UV_EPERM` unless they name the
    program's own ids, as for an unprivileged Unix process;
    `UV_PROCESS_DETACHED` needs nothing.
- **`uv_kill`** ends another process (`SYS_KILL`), whichever signal is
  asked for: LeptOS signals stay inside a process. The exit callback still
  reports the signal that was sent. Signal 0 asks whether the process is
  there. A signal for the program itself is raised as usual.
- **Networking**: IPv4 TCP and UDP. No IPv6, multicast, Unix-domain
  sockets (`uv_pipe_bind`/`uv_pipe_connect` fail), or passing handles
  between processes. `uv_interface_addresses` gives `lo` and, once netd has
  an address, `eth0`.
- **System information** comes from the kernel (`procstat`): memory, uptime,
  one CPU (its name from CPUID, its busy and idle time from tick
  sampling). The load average is 0; the resident set is what `malloc` has
  from the system; there is one process priority (0).
- **Not on LeptOS**: file system events (`uv_fs_event` gives `ENOSYS`; use
  `uv_fs_poll`), `uv_fs_fchmod`/`uv_fs_fchown` (`ENOSYS`; the path versions
  work), resource limits. A process title
  set with `uv_set_process_title` is the program's own: `ps` does not show
  it.

## What the patch changes

`leptos.patch`, against the v1.53.0 tag:

| File | Change |
|---|---|
| `CMakeLists.txt` | the LeptOS sources and flags (`if(LEPTOS)`); tests without a shared library |
| `include/uv/unix.h` | `uv/posix.h` for `__LeptOS__`, before `__linux__`; no `O_DIRECT` |
| `src/unix/leptos.c` | new: system information, `uv_exepath` from `argv[0]`, the system calls, stand-ins for what libc lacks (`gethostname`, `pathconf`, `fchmod`, ...) |
| `src/unix/leptos-include/` | new: `sys/un.h`, `net/if.h`, and the constants libuv names that LeptOS's `sys/socket.h` and `netinet/in.h` leave out; only while building libuv |
| `src/unix/process.c` | the spawning, reaping, pipes and `uv_kill` above; the `fork` path left out |
| `src/unix/posix-poll.c` | waking to reap children |
| `src/unix/core.c`, `fs.c`, `tcp.c`, `tty.c`, `src/strscpy.c` | `statvfs`, `utimensat`, times-only `getrusage`, no priorities or rlimits, no `ifaddrs` or `ptsname`, copyfile's mode by path |
| `test/` | the runner on `posix_spawn`, a 1 MiB stack, no file limits |

## Tests

**On Linux**, `test/run_host_tests.sh` builds libuv twice: unpatched, and
with the LeptOS code paths compiled in (`__LeptOS__`, the poll backend,
spawning, pipes, reaping and `uv_kill` as on LeptOS; `test/host_syscalls.c`
stands in for the system calls). It runs every test in both and lists the
ones whose result differs.

**On LeptOS**, install `uv-tests.lapp` and run the tests from a folder you
can write to that holds the fixtures:

```sh
mkdir -p ~/uvtest/test && cp -R /apps/uv-tests/share/uv-tests/test/fixtures ~/uvtest/test/
cd ~/uvtest && uv_run_tests            # every test
cd ~/uvtest && uv_run_tests spawn_stdout     # one
```

Tests of what LeptOS does not have (IPv6, multicast, Unix-domain pipes,
`ipc`, `fork`, file system events, `fchmod`) fail or skip there.

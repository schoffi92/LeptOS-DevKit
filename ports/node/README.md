# Node.js for LeptOS

Node.js 16.20.2, built with the devkit's C++ toolchain (`docs/cpp.md`) on
the V8 of `ports/v8` (9.4, jitless) and the libuv of `ports/libuv` (1.53,
its LeptOS paths). `build.sh` makes `node.lapp`: one program, `bin/node`,
with all of Node's own JavaScript compiled in, and its licence.

```sh
ports/libcxx/build.sh                      # once, if not done
WORK=$HOME/node-work ports/node/build.sh   # an hour or two on 12 cores
pkg install ports/node/node.lapp
```

On LeptOS, run it from a shell as `/apps/node/bin/node` (packs are not on
`PATH`), or open a `.js`, `.mjs` or `.cjs` file from the desktop, which runs
it in a Terminal:

```sh
/apps/node/bin/node                 # the REPL
/apps/node/bin/node server.js
```

Why 16: it is the Node whose V8 `ports/v8` has, so what LeptOS needs of V8
was settled there, and it builds with this machine's gcc 9 and libc++ 12.
Node 16 is past its end of life (September 2023), and so is its OpenSSL
1.1.1: no more security fixes. A current Node needs clang and C++20, which
`ports/clang` now gives; that is the next step, not this port.

## What works

Everything in Node's core but what the next section lists: the module
systems (CommonJS, ES modules, top-level `await`), `fs` (and `fs/promises`,
streams), `net`, `http`, `https`, `http2`, `tls`, `dgram`, `dns`, `zlib`
(with Brotli), `crypto` (the whole OpenSSL: hashes, ciphers, keys, KDFs,
`webcrypto`), `child_process` (`spawn`, `exec`, `execFile`, their `Sync`
forms), `worker_threads` (with `SharedArrayBuffer` and `Atomics`), `timers`,
`readline`, `repl` (with history in `~/.node_repl_history`), `os`,
`process`, `async_hooks`, `perf_hooks`, `process.report`.

`https` reaches the internet: Node carries its own root certificates.

## What is not there

| | Why |
|---|---|
| WebAssembly, WASI | Jitless V8 has no WebAssembly (LeptOS never lets memory be writable and executable at once) |
| `fetch()` (experimental in 16) | undici parses HTTP with a WebAssembly build of llhttp; use `http`/`https` |
| `--frozen-intrinsics` | It freezes WebAssembly's objects too, and there are none |
| `--prof`, the CPU profiler | No samples: V8's sampler needs a `ucontext_t` in signal handlers (`ports/v8`) |
| `--predictable-gc-schedule` | Hangs at start: V8 9.4's own bug in lite mode (`lite_mode` sets `max_semi_space_size` to 1 through `optimize_for_size`, this flag sets it to 4, and V8 applies the two in turn forever) |
| `Intl`, locale-aware strings | No ICU: `Intl` is undefined, `toLocaleString()` gives the C locale's forms, `normalize()` gives the string as it is |
| `--inspect` (Chrome DevTools) | Built without the inspector |
| `child_process.fork()`, IPC, `cluster` | libuv on LeptOS has no IPC pipes (no `socketpair`, no passing descriptors): `fork()` fails, and so does `cluster` |
| Unix-domain sockets, named pipes | No `AF_UNIX` on LeptOS: `net.createServer(path)` and `net.connect(path)` fail |
| IPv6, multicast | LeptOS has IPv4 TCP and UDP only |
| `fs.watch`, `node --watch` | No file system events (`ENOSYS`); `fs.watchFile` (polling) works |
| `fs.fchmod`, `filehandle.chmod()` | LeptOS has no `fchmod` (`ENOSYS`); `fs.chmod` by path works |
| `os.setPriority()` | LeptOS has one process priority |
| `process.setgroups()`, `process.initgroups()` | No supplementary groups: `EPERM` (but `setgroups([])`) |
| npm, corepack | Not in the pack (npm alone is thousands of files) |
| Native addons | Not tried: there are no Node headers in the pack, and nothing builds `.node` files for LeptOS yet |

Packages of plain JavaScript work. Install them with npm on another
machine, then copy the `node_modules` folder next to your script, or into
`~/.node_modules`, which `require` searches as on any system.

## How it differs from Node on Linux

| | |
|---|---|
| Speed | V8 runs JavaScript in its interpreter (Ignition) only: several times slower than Node with its JIT, much like `node --jitless` |
| File descriptors | LeptOS gives a process 32. Node holds 17 from the start: libuv's wake-up pipes (two descriptors each, as there is no `eventfd`) and stdio. That leaves 15 for files and sockets; each `Worker` takes 4 or 5 of them, so three workers is the most |
| Memory | Pages are real at once (no reserving without memory behind it); a typed array over 256 MiB fails (`ports/v8`). `process.memoryUsage().rss` is what `malloc` has from the system (`ports/libuv`) |
| `process.title` | The program's own: `ps` does not show it |
| `process.platform` | `'linux'` (LeptOS has Linux's ABI), so packages treat it as Linux; `os.type()` and `os.release()` are LeptOS's `uname` |
| Stack | 8 MiB for the main thread (`posix_stack_size`, in `leptos.cc`); V8's own limit sits under it, so deep recursion ends in a `RangeError`, not a crash |
| Child processes | `posix_spawn`; stdio pipes go one way each (`ports/libuv`) |
| `process.report` | No native stack (no `backtrace`); `userLimits` are LeptOS's (32 files, the 8 MiB stack, no core files) |
| `dns.lookupService()` | The port's number as its service (no services database) |
| `os.loadavg()` | Zeros (`ports/libuv`) |

## What the port changes

`build.sh` fetches Node 16.20.2, applies `ports/v8/leptos.patch` (V8) and
`leptos.patch` (the rest), copies `leptos.cc` and `include/` to
`src/leptos/`, and configures a cross build: jitless V8 without WebAssembly,
no ICU, no inspector, OpenSSL without assembly, libuv from `ports/libuv`
(built first if missing), and `node_leptos` for node.gyp.

`leptos.patch`:

| File | Change |
|---|---|
| `node.gyp`, `node.gypi` | `node_leptos`: `leptos.cc` and `src/leptos/include` in, no large code pages, no `openssl` program (for Node's tests only) |
| `src/node.cc` | no WebAssembly trap handler |
| `src/node_main.cc` | no `getauxval(AT_SECURE)` |
| `src/debug_utils.cc` | no `backtrace`, `dladdr` or `dl_iterate_phdr` |
| `src/node_report.cc` | no per-thread resource usage (LeptOS's `struct rusage` has the times only) |
| `src/tcp_wrap.cc` | `IN6_IS_ADDR_LINKLOCAL`, which LeptOS's headers leave out |
| `deps/cares` | IPv4 only: no `<net/if.h>`, interface names or scope ids; the `IN_CLASS` and `IN6_IS_ADDR_` macros |
| `deps/openssl` | no `AF_UNIX`, `syslog` or `dladdr`; randomness from LeptOS's `getrandom`, not `syscall(2)`; not Linux's `/dev/random` wait (it needs System V shared memory) |
| `deps/uvwasi` | no `fd_readdir` (no `telldir`, `seekdir`; and nothing to run WASI) |

`leptos.cc` has what LeptOS's libc lacks: `posix_stack_size`, `getrlimit`
and `setrlimit` (LeptOS's limits, none changeable), `setgroups`,
`initgroups`, `gethostname` (uname's), `getgrnam_r` (from `getgrnam`) and
`getservbyport_r` (none). `include/sys/resource.h` adds the limits' names
to LeptOS's header, for Node's sources only.

## Files

| File | What |
|---|---|
| `build.sh` | fetch, patch, configure, build, pack (`./build.sh clean` removes what it made) |
| `leptos.patch` | Node's changes, above (V8's are `ports/v8/leptos.patch`) |
| `leptos.cc`, `include/sys/resource.h` | what LeptOS's libc lacks |
| `manifest.json` | the pack's manifest |
| `test/run_host_tests.sh`, `test/checks.js`, `test/suite.skip` | the tests |

## Tests

`test/run_host_tests.sh` (after `build.sh`, with the same `WORK`):

- **The pack's `bin/node`**: it starts through `/lib/ld.so`, needs only
  `libc.so.2`, finds each of its imports among libc's exports, exports
  `posix_stack_size`, and nothing in it calls `socketpair`. The pack holds
  what its manifest lists.
- **Node for this machine with LeptOS's code paths**: the same source and
  patches, with `__LeptOS__` defined (V8's, OpenSSL's, c-ares' and Node's
  LeptOS paths), on libuv with its LeptOS paths (`poll`, `posix_spawn`,
  one-way pipes; `ports/libuv/test/host_syscalls.c` in place of LeptOS's
  system calls), put in place of `bin/node` in the unpacked pack. Then,
  with LeptOS's limit of 32 descriptors: `checks.js` (the language,
  workers, `fs`, `zlib`, `crypto`, TCP, HTTP, HTTPS, UDP, DNS, child
  processes, `fork`'s failure, modules, the report, deep recursion), how
  many descriptors node holds when it starts, and the REPL on a terminal.
- **`run_host_tests.sh suite`**: Node's own tests (`test/parallel`,
  `test/sequential`) on that build, but those `suite.skip` lists, each with
  its reason.

Last run: every check passes, and 2972 of Node's tests pass, none fail.
`suite.skip` leaves out 127: 92 need IPC, 12 `fs.watch`, 6 `fchmod`, 9
WebAssembly (`fetch` and `--frozen-intrinsics` among them), and 8 more:
Unix sockets, process priority, `ps` and the title, the profiler, RSS as
LeptOS counts it, V8's `--predictable-gc-schedule` bug, and two that
depend on the order libuv's `poll` backend gives events.

On LeptOS itself, nothing has run yet: the simulator runs no C or C++
programs. A first run, from a folder with `checks.js` and a copy of Node's
`test/fixtures/keys` as `keys` (for the HTTPS check):

```sh
/apps/node/bin/node -e "console.log(1 + 1)"
LEPTOS_PATHS=1 /apps/node/bin/node checks.js . --on-leptos
```

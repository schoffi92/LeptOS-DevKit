# V8 9.4 on LeptOS

V8, Chrome's JavaScript engine, version 9.4.146.26 (the one Node.js 16
has), built for LeptOS with the devkit's C++ toolchain (`docs/cpp.md`).
`build.sh` makes:

- `d8.lapp`: `d8`, V8's shell (`d8 script.js`, or a prompt).
- `dist/include` and `dist/lib/libv8.a`: V8 for programs that embed it
  (`leptos-c++ -I dist/include app.cpp dist/lib/libv8.a`).

```sh
ports/libcxx/build.sh                  # once, if not done
WORK=$HOME/v8-work ports/v8/build.sh   # about an hour on 12 cores
```

`examples/hello.cc` embeds V8: it runs a script given on the command line,
with a `native.twice()` function written in C++:

```sh
cd ports/v8
leptos-c++ -O2 -I dist/include -o hello examples/hello.cc dist/lib/libv8.a
```

A program with V8 is about 16 MB (20 MB for d8, stripped): the embedded
builtins and the startup snapshot are most of it.

`ports/node` builds Node.js 16 on this V8, with this port's `leptos.patch`.

## How it differs from V8 on Linux

- **The JIT keeps to W^X.** LeptOS never lets memory be writable and
  executable at once. V8 writes its code first and then makes it
  executable, and back again to change it (its own way, with
  `write_code_using_rwx` off, which here cannot be turned on). Only the
  thread that runs a heap's JavaScript changes its code, so nothing runs a
  page while it is being written.
- **16 MB for code**, for each isolate (a Node `Worker` is one), not V8's
  128 MB: what V8 reserves is real memory here. `--code-range-size=N` (in
  MB, 3 to 128) changes it. When it is nearly full, V8 collects garbage,
  and if that does not help, functions and regular expressions not compiled
  yet stay in the interpreter: slower, but the program goes on.
- **`--jitless`** still works: the interpreter only, and 3 MB for code.
- **No WebAssembly**: V8 changes its code while other threads may be
  running it, which W^X does not allow; that needs work of its own. **No
  `Intl`** (V8 is built without ICU: `toLocaleString` gives the C locale's
  forms), **no inspector** (no Chrome DevTools).
- **No pointer compression.** It reserves 4 GiB at a time; LeptOS's `mmap`
  gives at most 256 MiB per call, and its pages are real memory at once.
- **Memory is real.** LeptOS's `mmap` gives zeroed pages at once, with no
  reserving of address space without memory behind it, so what V8
  "reserves" it has. Its heap grows by 256 KiB pages, which is fine; very
  large typed arrays (over 256 MiB) fail.
- **Stacks.** `d8` asks for an 8 MiB main stack (`posix_stack_size`), and
  V8's own threads get 2 MiB (LeptOS's default, 256 KiB, is less than V8's
  `--stack-size`). A program embedding V8 must define
  `extern "C" const size_t posix_stack_size = 8 * 1024 * 1024;` itself.
- **No profiler samples, no crash dumps.** LeptOS's signals have
  `SA_SIGINFO` now, but no `ucontext_t` (the handler's third argument is
  LeptOS's own `struct rat_sigcontext`) and no `backtrace()`: `--prof`
  and the CPU profiler record no samples, and a crash prints no stack.
- **d8's `os.system`** uses `fork` and `execvp`, which LeptOS has had since
  the 2026-12-24 devkit (not in the simulator). It is built unchanged and
  has not been tried.

## What the patch changes

`leptos.patch`, against Node 16.20.2's `deps/v8` and `tools/v8_gypfiles`:

- `include/v8config.h`: `V8_OS_LEPTOS` (with `V8_OS_LINUX` and
  `V8_OS_POSIX`: LeptOS has Linux's ABI), and no glibc `<features.h>`.
- `src/base/platform/platform-posix.cc`: "no access" pages are read-only
  (pages are always readable); no `madvise`, `MAP_NORESERVE` or
  `syscall(gettid)` (thread ids are counted); commits are not lazy; a
  failed partial `munmap` keeps the slack instead of stopping; each
  thread's stack start is taken where it starts (no `pthread_getattr_np`),
  the main thread's from a static constructor; threads get 2 MiB stacks.
- `src/base/platform/platform-posix-time.cc`: the time zone's name and
  offset without `tm_zone` and `tm_gmtoff` (newlib has neither).
- `src/base/platform/platform-linux.cc`: no `mremap` (`RemapShared`
  fails, which its callers allow).
- `src/base/debug/stack_trace_posix.cc`, `src/libsampler/`: no
  signal-based stack dumps or samples.
- `src/base/cpu.cc`, `src/base/sys-info.cc`: no `<linux/auxvec.h>`, no
  `getrlimit`.
- `src/flags/flag-definitions.h`, `src/heap/heap.cc`,
  `src/heap/code-range.h`: never write+execute; `--code-range-size`; is
  there room for more code (`CodeRange::NearlyFull`).
- `src/codegen/compiler.cc`, `src/regexp/regexp.cc`: compile only if so.
- `src/d8/d8-posix.cc`: d8's 8 MiB stack.
- `tools/v8_gypfiles/d8.gyp`: a dependency on a target Node 16 no longer
  has.

## Tests

`test/jit.js` checks that code is compiled, goes back to the interpreter
when a guess was wrong, and stays right through exceptions, garbage
collection and more code than fits. For `d8` and for Node:

```sh
d8 --allow-natives-syntax --expose-gc jit.js
```

`test/wx.c` keeps a Linux build to LeptOS's rule for executable memory;
`ports/node/test/run_host_tests.sh` uses both.

LeptOS's own `d8` and `node` pass it in the simulator, which refuses
writable and executable memory as LeptOS does. There, on a PC, in
milliseconds:

| | `--jitless` | with the JIT |
|---|---|---|
| calls (`fib`) | 372 | 26 |
| arithmetic (Mandelbrot) | 500 | 11 |
| typed arrays (sieve) | 368 | 14 |
| a `Map` and small objects | 128 | 77 |
| sorting | 301 | 180 |
| JSON | 204 | 190 |
| regular expressions | 116 | 21 |

(The middle one of five runs each. JSON is C++ in V8 anyway.)

On LeptOS 2027.1 itself a small script ran (a `Map`, recursion, sorting, JSON).
Not measured there yet:

- whether `munmap` takes part of a mapping (if not, each 256 KiB heap page
  costs up to twice that);
- whether `mprotect` to read-only works on any page (V8's "no access");
- how much memory a small script takes, with every page real;
- what switching a page between writing and running costs.

A first run: `d8 -e "print(1 + 1)"`, then `jit.js` as above.

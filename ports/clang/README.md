# clang for the devkit

LLVM 23.1.8's clang and lld, built from source for this machine, and LLVM's
libc++ 23 (with libc++abi and libunwind) built with that clang for LeptOS.
With them, `bin/leptos-clang` and `bin/leptos-clang++` compile for LeptOS
as `leptos-cc` and `leptos-c++` do with this machine's gcc 9 and libc++ 12,
but with current C and C++: C23, C++20, most of C++23 and some of C++26.

This is what a current V8 (and so Node.js) needs: both have required clang
and C++20 for years. `leptos-cc` and `leptos-c++` stay as they were, so the
ports built with them (V8 9.4 among them) are unchanged.

```sh
WORK=~/leptos-clang ports/clang/build.sh   # once: an hour or more
leptos-clang++ -O2 -std=c++23 -o tool main.cpp
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<devkit>/cmake/leptos.cmake -DLEPTOS_CLANG=ON
```

## What it installs

All of it in the devkit's `clang/` folder (not tracked by git), 264 MB plus
libc++:

| Path | What |
|---|---|
| `clang/bin` | `clang`, `clang++`, `ld.lld`, `llvm-ar`, `llvm-ranlib`, `llvm-nm`, `llvm-objcopy`, `llvm-objdump`, `llvm-strip`, `llvm-readelf`, `llvm-size`, `llvm-symbolizer`, `llvm-addr2line`, `llvm-cxxfilt`: programs for this machine |
| `clang/lib/clang/23/include` | clang's own headers (`stddef.h`, `stdarg.h`, the x86 intrinsics, ...) |
| `clang/leptos` | libc++ for LeptOS: `include/c++/v1`, `lib/libc++.a`, `lib/libc++abi.a`, `lib/libunwind.a` |

Programs are linked as before, with this machine's `ld` and gcc's `libgcc.a`
(for `__udivti3` and the like), so a program from `leptos-clang` has the
same layout as one from `leptos-cc`: text at 0x400000, `/lib/ld.so`, only
`libc.so.2` needed.

## build.sh

| Command | What |
|---|---|
| `./build.sh` | both stages |
| `./build.sh clang` | stage 1: clang and lld, with this machine's g++ (7.4 or later), into `clang/` |
| `./build.sh runtimes` | stage 2: libc++, libc++abi and libunwind for LeptOS, with `leptos-clang++`, into `clang/leptos` |
| `./build.sh clean` | remove `WORK` (not what it installed) |

- `WORK` (default `ports/clang/work`) holds the sources and builds, about 15
  GB. On WSL, a folder in Linux's own file system (`WORK=~/leptos-clang`)
  builds several times faster than one under `/mnt`.
- `JOBS` (default: every CPU) is how many compile jobs run at once; links
  run two at a time. On WSL, if Windows runs short of memory, use `JOBS=6`.
- CMake 3.20 or later is needed. If this machine's is older (Ubuntu 20.04
  has 3.16), `build.sh` fetches CMake 3.31.8 into `WORK`.
- Only the clang driver, lld and the binutils above are built (X86 only,
  no tests, no `libclang`), so a rebuild after `./build.sh clean` takes
  an hour or more.

## What the patch changes

`leptos.patch`, against the llvm-project 23.1.8 release, in the runtimes
only (clang and lld are built as they come):

| File | Change |
|---|---|
| `libcxx/include/__configuration/platform.h` | LeptOS is Linux's ABI with newlib: `<_newlib_version.h>`, not glibc's `<features.h>` (the build also sets `RUNTIMES_USE_LIBC=newlib`) |
| `libcxx/src/atomic.cpp` | the portable `atomic::wait`, not `futex(2)` |
| `libcxx/src/regex.cpp` | newlib's ctype masks are `char`s; on x86, where `char` is signed, `_B` (0200) is negative and does not narrow into the regex class type: the same bits through `unsigned char` (an upstream bug, for every newlib on x86) |
| `libcxx/src/filesystem/operations.cpp`, `posix_compat.h` | no `openat`, `fdopendir`, `unlinkat`, `fchmod` or `fchmodat` on LeptOS: `remove_all` by `directory_iterator` (as on Windows), `permissions` and `copy_file` by `chmod` on the path. `current_path` uses `PATH_MAX`, from before LeptOS had `pathconf` (the 2026-12-24 devkit); it works either way |
| `libunwind/src/AddressSpace.hpp` | `dl_iterate_phdr` from the program's own ELF headers (`__ehdr_start`), no `dladdr` (as in `ports/libcxx`) |

`ports/libcxx/support/` adds `__dso_handle` and `posix_memalign` to
`libc++abi.a`, as for libc++ 12.

The devkit itself changed in three places for clang:

- `include/leptos/stdatomic.h`: with clang, the C11 atomics are on clang's
  `__c11_atomic` built-ins: clang's `__atomic` ones (gcc's) take no
  `_Atomic` objects, and libuv, for one, did not compile.
- `bin/leptos-c++`: libc++'s folder comes from `LEPTOS_LIBCXX` (default:
  the devkit), which `leptos-clang++` sets to `clang/leptos`.
- `cmake/leptos.cmake`: `LEPTOS_CLANG` (a CMake variable, or the
  environment variable) chooses `leptos-clang` and `leptos-clang++`.

## Tests

- **`test/modern.cpp`**: C++20 and C++23, language and library: `<format>`
  and `<print>` (with ranges and maps), ranges (`zip`, `enumerate`,
  `join_with`, `chunk_by`, `to`, `fold_left`), coroutines, concepts,
  `std::expected`, `consteval`, `constexpr std::vector`, `<bit>`,
  `<mdspan>`, `jthread` and `stop_token`, `atomic::wait`, the chrono
  calendar and its formatting, `format_error`. On Linux, against the same
  libc++ built for Linux, all 26 checks pass. Built for LeptOS, it needs
  nothing libc lacks; this test has not run on LeptOS yet:

  ```sh
  leptos-clang++ -O2 -std=c++23 -o modern ports/clang/test/modern.cpp
  ```

- **`ports/libcxx/test/cxxtest.cpp`** builds with `leptos-clang++ -std=c++20`
  (libc++ 23 has `atomic::wait` from C++20 only), also needing nothing libc
  lacks.
- **Every symbol** `libc++.a`, `libc++abi.a` and `libunwind.a` need from
  outside them is in LeptOS's `libc.so`, apart from `__divti3` and
  `__udivti3` (libgcc) and `__ehdr_start` (the linker).
- **libunwind**: `ports/libcxx/test/run_unwind_test.sh`'s check, against
  libunwind 23: exceptions thrown and caught through the `__ehdr_start`
  path, 4 of 4.
- **libuv** builds with `-DLEPTOS_CLANG=ON` (library and test runner).

## Not done

- **These tests on LeptOS**: none of the above has run on a LeptOS machine.
  Other programs made with this compiler have, on LeptOS 2027.1: clang
  itself (`../clang-native`), Ninja and 7-Zip.
- **No time zones**: `std::chrono::zoned_time` and the tz database are off
  (`LIBCXX_ENABLE_TIME_ZONE_DATABASE=OFF`); calendars and durations work.
- **Not in libc++ 23 yet**: `std::views::chunk`, among other C++23/26
  pieces upstream has not written.
- **C++ modules** (`import std;`) are not set up.
- **lld** is installed but `leptos-clang` links with this machine's `ld`,
  as `leptos-cc` does; `LD=$DK/clang/bin/ld.lld` should work but is
  untried.

# C++ on LeptOS

`bin/leptos-c++` compiles and links a C++ program for LeptOS, as
`leptos-cc` does a C one: this machine's g++ and ld, LeptOS's headers and
libraries, and LLVM's C++ library, libc++, with libc++abi and libunwind.

```sh
ports/libcxx/build.sh                     # once: builds libc++ and puts it in the devkit
leptos-c++ -O2 -Wall -o hello hello.cpp
leptos-c++ -std=c++2a -o tool main.cpp util.cpp helpers.c -lmgf
```

With CMake, `cmake/leptos.cmake` takes `leptos-c++` as the C++ compiler
once libc++ is in the devkit: `project(x CXX)` just works.

## What there is

- **libc++ 12.0.1** (LLVM, 2021): all of C++17; of C++20 what g++ 9 has
  (`-std=c++2a`): concepts in the language, `<span>`, `<bit>`,
  `std::atomic::wait`, designated initializers; not `<ranges>`,
  `<format>`, coroutines or modules. C++ is `gnu++17` unless `-std` says
  otherwise.
- **Exceptions and RTTI**, on by default (`-fno-exceptions` and `-fno-rtti`
  turn them off), with libc++abi and libunwind.
- **Threads**: `std::thread`, `std::mutex`, `std::condition_variable`,
  `std::async`, futures, `thread_local`, on LeptOS's pthreads
  (`docs/threads.md`).
- **iostreams, locales** (the C locale; newlib's locales), **regex,
  random** (`std::random_device` reads `getentropy`), **chrono**, and
  **`<filesystem>`**.
- LeptOS's own headers (`gfx.h`, `mgf.h`, `lept/*.h`, ...) can be included
  from C++ as they are. Lua's are C, as upstream: include them in
  `extern "C" { }`.

## How it differs from Linux

- **Static.** LeptOS has no shared C++ library: `libc++.a`, `libc++abi.a`
  and `libunwind.a` are linked into each program, which carries the parts
  it uses (a program with iostreams, threads, regex and filesystem is
  about 850 KB, before `strip`). No `-lstdc++` and no `-lc++` are needed;
  `leptos-c++` adds them.
- **Programs only.** `leptos-cc -shared` makes shared objects (Lua C
  modules, a pack's own libraries), but `leptos-c++ -shared` does not:
  libc++ is built without `-fPIC`, so it cannot go into a shared object.
  A C++ program can still use a pack's C libraries (`lib/libx.so`).
- **The stack.** A program starts on 16 KiB unless it says otherwise
  (`docs/threads.md`). iostreams and `std::regex` want more: define
  `extern "C" const size_t posix_stack_size = 1024 * 1024;` in the program.
  Threads get 256 KiB.
- **Exceptions stay in C++.** libunwind finds the unwind tables in the
  program itself (LeptOS's libc has no `dl_iterate_phdr`; all C++ code is
  in the program, since libc++ is static). An exception thrown through a
  C library's frames (a C++ callback given to `qsort` or to MGF, say) ends
  the program with `std::terminate`: catch it inside the callback.
- **`std::atomic::wait`** polls with a growing backoff instead of sleeping
  on a futex: LeptOS has futexes, but not Linux's `futex(2)`. Mutexes and
  condition variables are LeptOS's pthreads, which do use futexes.
- **No `std::locale("de_DE.UTF-8")`** and the like beyond what newlib
  knows: the "C" locale, and "C.UTF-8".

## How it is built

`ports/libcxx/build.sh` fetches libc++, libc++abi, libunwind and LLVM's
CMake files (12.0.1), applies `leptos.patch`, builds them with
`leptos-c++` through `cmake/leptos.cmake`, and installs
`include/c++/v1` and `lib/libc++.a`, `lib/libc++abi.a`,
`lib/libunwind.a` in the devkit. The patch:

- `libcxx/include/__config`: LeptOS is Linux's ABI with newlib, not glibc:
  it includes `<_newlib_version.h>` instead of glibc's `<features.h>`, so
  that libc++ takes its newlib paths.
- `libcxx/src/atomic.cpp`: the portable `atomic::wait`, not `futex(2)`.
- `libunwind/src/AddressSpace.hpp`: `dl_iterate_phdr` from the program's
  own ELF headers (`__ehdr_start`), and no `dladdr`.
- `libunwind/src/config.h`: `<alloca.h>` (newlib's `<stdlib.h>` has no
  `alloca`).

and `ports/libcxx/support/` adds to `libc++abi.a` what gcc's `crtbegin.o`
and a fuller libc would give: `__dso_handle` and `posix_memalign` (on
`aligned_alloc`).

For current C++, use clang (below) rather than a newer libc++ here.

## With clang: C++20 and C++23

`bin/leptos-clang++` is `leptos-c++` with the devkit's own clang 23 and
libc++ 23 (`ports/clang/build.sh`, which builds both and installs them in
the devkit's `clang/` folder): all of C++20, most of C++23 (`<format>`,
`<print>`, `<expected>`, `<mdspan>`, ranges with `zip`, `enumerate` and
`to`, coroutines, `jthread`) and some of C++26. `bin/leptos-clang` is the
same for C.

```sh
WORK=~/leptos-clang ports/clang/build.sh     # once: an hour or more
leptos-clang++ -O2 -std=c++23 -o tool main.cpp
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<devkit>/cmake/leptos.cmake -DLEPTOS_CLANG=ON
```

Arguments, linking, the stack and exceptions are as above. The two
libc++s are separate: `leptos-c++` keeps libc++ 12 (`include/c++/v1`,
`lib/`), and `leptos-clang++` uses `clang/leptos`. Object files from the
two must not be mixed in one C++ program. What is missing from libc++ 23
on LeptOS: the time zone database (`zoned_time`). `ports/clang/README.md`
has the details.

## Tests

`ports/libcxx/test/cxxtest.cpp` touches most of the library (exceptions
through deep frames and across threads, RTTI, streams, containers,
threads, `thread_local`, atomics, regex, random, locale, fstream and
filesystem) and prints how many checks passed: build it with
`leptos-c++ -O2 -o cxxtest ports/libcxx/test/cxxtest.cpp` and run it on
LeptOS. `ports/libcxx/test/run_unwind_test.sh` tests the libunwind change
on Linux itself.

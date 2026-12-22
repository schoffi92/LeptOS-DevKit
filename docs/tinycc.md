# TinyCC: a C compiler on LeptOS

`/bin/tcc` is [TinyCC](https://repo.or.cz/tinycc.git) (0.9.28rc, the
`mob` branch: `third_party/tinycc`, unmodified): a C compiler, assembler
and linker in one small program. It runs on LeptOS and makes LeptOS
programs, the same kind as the apps we build with gcc on the build
machine: x86-64 ELF, dynamically linked against `/lib/libc.so`, started by
`/lib/ld.so`.

    tcc -o hello hello.c && ./hello          a program file
    tcc -run hello.c arg1 arg2               compiled in memory and run at once
    tcc -run -lgfx window.c                  ... with a library: a window
    tcc -o window window.c -lgfx             the same, as a program file
    tcc -c part.c && tcc -o prog part.o main.c   objects, then a link
    tcc -E file.c                            preprocess only

The compiler itself is `/lib/libtcc.so`; `/bin/tcc` is upstream's own
driver (`tcc.c`) on top. A program can use the library too, and compile C
while it runs (`#include <libtcc.h>`; `src/user/apps/tcctest` shows how):
a function from a string, called at once, with symbols of the program
handed to it.

## What it compiles with

`src/user/lib/tcc/config.h` (what upstream's configure would write) sets
the paths; `mk/drive.mk` gathers the files into the drive:

| Path | What |
|---|---|
| `/usr/lib/tcc/include` | TinyCC's own headers (`stdarg.h`, `stddef.h`, `float.h`, ...) |
| `/usr/include/leptos` | our POSIX headers (`src/user/posix/include`): searched before newlib's, which some wrap with `#include_next` |
| `/usr/include` | newlib's C library headers; LeptOS's `gfx.h`, `image.h`, `audiodec.h`, `audio.h`, `libintl.h`, `rat/` and `lept/`; the OpenSSL subset (`openssl/`); and every other library's: zlib, libpng, libjpeg, WebP, FreeType (`freetype2/`: `tcc -I/usr/include/freetype2`), curl, Ogg and Vorbis, Lua, cJSON, libffi, Monocypher, libtcc, SDL 2, OpenGL, FFmpeg, dav1d |
| `/usr/lib/crt1.o` | a program's start code: `crt0_dyn`, the one our own apps start with |
| `/usr/lib/crti.o`, `crtn.o` | empty: TinyCC links them around every program, as on Linux |
| `/usr/lib/tcc/libtcc1.a` | TinyCC's helpers, linked into every program (long double and 64-bit conversions, `alloca`, atomics) |
| `/usr/lib/tcc/runmain.o` | `tcc -run`'s start code |
| `/lib/lib*.so` | the libraries to link against: `-lc` always, `-lgfx`, `-lz`, `-limage`, `-llua`, `-lffi`, ... |

They are the devkit's headers, the same set (the devkit's
`docs/libraries.md` lists which header goes with which library). Mbed
TLS's own API is not among them: `libtls.so` offers LeptOS's TLS client
and the OpenSSL subset instead.

## Four things that had to be right

**`__linux__`.** TinyCC predefines `__linux__` for every ELF target that is
not a BSD. newlib's `<sys/config.h>` then switches to Linux settings
(`__DYNAMIC_REENT__`, `__LARGE64_FILES`) that change how `errno` is found
and how big a `FILE` is: a program compiled so would disagree with
`libc.so`. TinyCC stays unmodified; libtcc is built with
`-Dtcc_new=tcc_new_upstream`, and `src/user/lib/tcc/leptos_tcc.c` is the
real `tcc_new()`: upstream's, then `#undef __linux__`, `#undef __linux`
and `#define __LeptOS__ 1`, applied right after the built-in macros as a
`-U`/`-D` on the command line would be. (`tcc -v` still says "x86_64
Linux": the driver prints that.)

**The integer type macros.** GCC predefines `__INT8_TYPE__`,
`__UINT_FAST16_MAX__` and the rest of that family; TinyCC only a few.
newlib's `<machine/_default_types.h>` builds `__int8_t` and friends from
them, and without them falls back to comparing `SCHAR_MAX` and the like
from `<limits.h>`. That fails when `<limits.h>` is the first header a
program includes: it is only half read at that point, `__uint8_t` never
appears, and the next `<stdio.h>` stops with "';' expected (got
'__sa_family_t')". `<ffi.h>` begins that way, which is how it showed. The
same `tcc_new()` defines the missing ones with GCC's values for x86-64
(`gcc -dM -E`). newlib's `<limits.h>` still says "ARG_MAX redefined" and
"PATH_MAX redefined" when it comes first: it defines both outside its
include guard, then `<sys/syslimits.h>` again. GCC hides warnings from
system headers and TinyCC does not; the values end up the same (1024 for
`PATH_MAX`), so they are only noise.

**The start code's section.** `crt0_dyn.asm` keeps `_start` in a section
named `.text.start`. NASM makes a section with a name it does not know
non-executable data; GNU ld put it with the code anyway (by its name, in
`user.ld`), but TinyCC links by the flags, so the first program it made
faulted on its very first instruction. The section now says `exec`.

**`tcc -run` and W^X.** `-run` puts the code in `malloc`ed memory and then
needs it executable: `mprotect`, which libc now has. The kernel never
lets a page be writable and executable at once, so TinyCC is configured
with `CONFIG_RUNMEM_RO=2` (code read+execute, constants read-only, data
read/write). The run memory is above 4 GiB, so `libtcc1.a` and
`runmain.o` are built `-fPIC`, as upstream builds them. The program's
calls into libc and the libraries are found with `dlsym`, and `-lgfx`
loads `libgfx.so` with `dlopen` (`docs/shared_libraries.md`, "dlopen").

## Off

Stack backtraces (`-bt`) and bounds checking (`-b`) need signals and
`ucontext`, and the lock that lets threads share libtcc needs pthreads:
LeptOS has none of them, so they are configured out. Thread-local
variables do not work with `-run`.

## Tests

At boot (`launch.list`):

- `tcctest` uses `libtcc.so`: a function compiled from a string, given a
  variable of the program; `sqrt` and `strlen` found in `libc.so`; a
  callback into the program; the code page executable and refused
  write+execute; a whole program through `tcc_run`; a syntax error with its
  line number in the error callback.
- `/bin/tcc` compiles `/apps/tests/share/tcc/hello.c` to `/tmp/tcchello`,
  which runs; then `tcc -run` runs the same file. It checks the macros
  (no `__linux__`), a constructor, `FILE` (write a file, read it back),
  `errno`, long double and 64-bit conversions, `qsort` calling back, `malloc`
  and the environment.
- `tcc -run -lffi /apps/tests/share/tcc/ffi.c` uses libffi from C compiled
  on LeptOS: `strtol` called from a description, and a closure (whose
  function TinyCC compiled into memory) as `qsort`'s comparator
  (`docs/libffi.md`).

`window.c`, beside it, opens a window (`tcc -run -lgfx
/apps/tests/share/tcc/window.c` in a Terminal).

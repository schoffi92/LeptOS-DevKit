# CMake for LeptOS

CMake 3.31.8, built with the devkit as a pack: `cmake.lapp`, with `cmake`,
`ctest` and `cpack` in `bin/`. Once the pack is installed, run it from a
shell as `cmake`, the others as `/apps/cmake/bin/ctest` and
`/apps/cmake/bin/cpack` (packs are not on `PATH`: only a program named
like its pack starts by its name alone).

```sh
WORK=~/leptos-cmake JOBS=6 ./build.sh    # fetch, patch, build: cmake.lapp (on Linux or WSL)
./build.sh clean
pkg install cmake.lapp
```

`build.sh` needs libc++ in the devkit (`ports/libcxx/build.sh`) and builds
`ports/libuv` first if it hasn't been built. CMake uses LeptOS's own
`libcurl.so` and `libz.so`, our libuv 1.53 port, and its own bundled
copies of the rest (libarchive, expat, jsoncpp, zstd, liblzma, bzip2,
librhash, cppdap).

## On LeptOS

The compilers on LeptOS are `/bin/tcc` (`docs/tinycc.md`) and, for C++ too,
clang (`ports/clang-native`), and the Unix
Makefiles generator needs GNU make (`ports/make`). CMake looks for make in
`/apps/make/bin` as well as on `PATH`.

```sh
CC=tcc /apps/cmake/bin/cmake -S . -B build
/apps/cmake/bin/cmake --build build
/apps/cmake/bin/cmake -S . -B build2 -DCMAKE_C_COMPILER=/apps/clang/bin/clang \
    -DCMAKE_CXX_COMPILER=/apps/clang/bin/clang++
```

`uname` says `LeptOS`, so a native build uses
`Modules/Platform/LeptOS.cmake`, which comes with the port. Programs and
shared libraries are ELF, loaded by `/lib/ld.so` with RUNPATH as on Linux,
and `CMAKE_DL_LIBS` is empty because `dlopen` is in libc.

**The first run** prints `cmake: unpacking its modules into
~/.cache/cmake-3.31.8-<id>`. A pack holds at most 256 files, and CMake's
own (Modules, Templates, Help) are some 3800. So the pack carries them as
one archive, `share/cmake-3.31.tar.gz` (2 MB), with `share/cmake-3.31.id`
beside it, the start of the archive's SHA-256. cmake, ctest or cpack
unpacks it the first time any of them runs; the patch does this in
`cmSystemTools::FindCMakeResources`.
- It unpacks into a temporary folder and renames it into place, so a
  folder is whole or not there, and two cmakes starting at once don't
  clash.
- A new pack has another id, so it gets a folder of its own: a cmake still
  running from the same pack keeps its folder. Once the new folder is in
  place, the folders of earlier packs of 3.31.8 are deleted.
- Without `HOME` it uses `/tmp/cmake-cache-<uid>`, a folder of the user's
  own.
- If it can't unpack (a cache it can't write), cmake says `could not
  unpack` and stops: it finds no modules.

## How it differs

| CMake wants | On LeptOS |
|---|---|
| `fork` and `exec` to run programs | libuv's `uv_spawn`, which our libuv port does with `posix_spawn`: `execute_process`, `try_run`, custom commands, ctest's tests. kwsys's own process code (only the deprecated `exec_program()`) uses LeptOS's `fork` and `exec` |
| CMake's own build to see a Unix system | `-DUNIX=1`: `leptos.cmake`'s system is `Generic`, which CMake's build would take for Windows |
| `__linux__` to mean Linux | gcc defines it for LeptOS too. The patch undefines it in kwsys's `SystemTools.cxx` and `SystemInformation.cxx` (no `<linux/fs.h>`, `rlimit` or Linux `si_code` values) and leaves out the Green Hills generator |
| `fchdir` (libarchive's `archive_read_disk_posix.c`) | the patch: a stand-in that fails. Walking a tree with `archive_read_disk_open` doesn't work; CMake doesn't use it. `cmake -E tar` and cpack add files one at a time and work |
| `fchmod` (libarchive) | the patch: `chmod` by name, where libarchive called `fchmod` without checking `HAVE_FCHMOD` |
| `timezone` (libarchive's ISO 9660 writer) | newlib's `_timezone` |
| `curl_proxytype` (ctest) | LeptOS's newer `curl.h` gives the `CURLPROXY_*` values as `long`: the member is a `long` |
| a main stack of some megabytes | 16 KiB unless a program asks: the patch asks for 8 MiB (`posix_stack_size`) in cmake, ctest and cpack |

`leptos.patch` holds the changes (13 files). The flags `Platform/LeptOS.cmake`
gives the linker (`-Wl,-rpath,DIR`, `-Wl,-soname,NAME`,
`-Wl,--export-dynamic`) are forms TinyCC's `-Wl` takes (`libtcc.c`,
`link_option`).

## Tests

LeptOS can't run CMake's test suite, and the simulator runs only Lua apps.
`test/run_host_tests.sh` builds CMake for this machine from the same
patched source, with `__LeptOS__` defined for the C++ files. It lays it out
as the pack is (`bin/`, `share/cmake-3.31.tar.gz` and `.id`, nothing unpacked)
and checks, with a new `HOME`:

- the first run unpacks the modules, and the next one doesn't; a pack
  with another id unpacks into a new folder and deletes the old one;
  without `HOME` it uses `/tmp/cmake-cache-<uid>`; a cache it can't write
  gives `could not unpack`;
- `--help-command` reads the unpacked Help;
- ctest and cpack run;
- a C project with a subdirectory, a static library, a check, a configured
  header, a test and a package configures and builds with
  `-G "Unix Makefiles" -j4`, and its test passes. The make it uses is
  `ports/make/test/run_host_tests.sh`'s if that has been run: built with
  make's `leptos.patch`, running commands with `posix_spawn`;
- cpack makes the package, `cmake -E tar` packs and lists folders, and
  touching `CMakeLists.txt` makes the build run cmake again;
- `-DCMAKE_SYSTEM_NAME=LeptOS` loads `Platform/LeptOS.cmake`: a shared
  library gets its SONAME, a program its `$ORIGIN` RUNPATH, and no `-ldl`.

What these tests don't cover: how cmake starts programs on LeptOS. The
host build uses CMake's bundled libuv, which starts them with `fork`; on
LeptOS, `execute_process`, `try_run`, custom commands and ctest's tests go
through our libuv port's `posix_spawn` path. libuv's own tests check that
path on Linux (`ports/libuv`, "Tests"), not under cmake.

On LeptOS 2027.1 itself, cmake with clang and GNU make has built a C++ program
of two files (2 January 2027). Its first look at the compilers took more than a
minute, as each start of clang takes some 4 seconds. ctest, cpack and TinyCC
have not been tried there.

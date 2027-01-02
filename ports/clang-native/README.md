# clang and lld on LeptOS

LLVM 23.1.8's clang and lld as a pack, `clang.lapp`: a C and C++ compiler that
runs on LeptOS and makes programs for it, with libc++ 23 and LLVM's tools for
object files. (`ports/clang` is the other one: it runs on your PC and is what
the devkit compiles with.) Once the pack is installed, type `clang`; the rest
is in `/apps/clang/bin`.

```sh
WORK=~/leptos-clang ./build.sh      # clang.lapp (on Linux or WSL, after ports/clang)
./build.sh clean
sudo pkg install clang.lapp
```

`WORK` is the folder `ports/clang` was built in; another 5 GB go there. The
build compiles all of LLVM again, 3300 files.

## Use

```sh
clang -O2 -Wall -o hello hello.c
/apps/clang/bin/clang++ -std=c++23 -o tool main.cpp
clang -o view view.c -lSDL2 -lm
clang -c start.S
/apps/clang/bin/llvm-ar rcs libmine.a a.o b.o
/apps/clang/bin/llvm-objdump -d hello
```

The C library's headers are the system's own (`/usr/include`, which TinyCC uses
too) and its libraries those in `/lib`. libc++ comes with the pack and goes into
the program, which then needs only `libc.so`.

## What is in it

| | |
|---|---|
| `bin/llvm` | all of the tools in one program, 94 MB |
| `bin/clang`, `clang++`, `ld.lld`, `llvm-ar`, `llvm-ranlib`, `llvm-nm`, `llvm-objcopy`, `llvm-strip`, `llvm-objdump`, `llvm-readobj`, `llvm-readelf`, `llvm-size`, `llvm-symbolizer`, `llvm-addr2line`, `llvm-cxxfilt` | small programs that start it by that name (`launcher.c`): a pack holds no links |
| `lib/leptos` | libc++, libc++abi, libunwind, compiler-rt's builtins, and empty `libm`, `libpthread`, `libdl`, `librt` and `libSDL2main`, as LeptOS has theirs in other libraries |
| `lib/clang/23.tar.gz` | clang's own headers and libc++'s, some 1200 files |

## How it differs

| | On LeptOS |
|---|---|
| **First run** | unpacks the headers into `~/.cache/clang-23-<id>`, as a pack holds at most 256 files. A new version of the pack replaces them |
| **Many files at once** | a program starts with at most 64 arguments and 4096 bytes, environment included. Put more into a file and name it: `clang -o app @objects`. clang itself does so for the programs it starts |
| **Temporary files** | go into `$TMPDIR` if that folder exists, otherwise into `/tmp` |
| **Starting it** | a program that starts another reads all of its file first: 94 MB here, for each of the two or three programs a compile and link takes |
| **Threads** | none in clang and lld: there is one CPU. Programs you compile can have them |
| **Stack** | a program starts on 16 KiB. For more: `const size_t posix_stack_size = 1024 * 1024;` in it (`extern "C"` and `extern const` first in C++) |
| **C++ and some system headers** | `<sys/ioctl.h>`, `<sys/stat.h>` and seven others don't say that their functions are C: include them inside `extern "C" { }` (`ports/compat-c++`) |
| **File times** | `llvm-ar x` with `o` and `llvm-objcopy -p` fail: LeptOS sets no times through an open file |
| **Left out** | processors other than x86, sanitizers, the static analyzer, modules' `import std`, `clang-format` and `clang-tidy`, a debugger |

## Tests

Tried on LeptOS 2027.1 itself (2 January 2027, VirtualBox, 3 GB of memory): a C
and a C++23 program (format, exceptions, containers), and a C++ program of two
files with Make, with Ninja and with CMake. A LeptOS from before that day does
not start clang: its programs could have 16 MiB at most.

Each start of `bin/llvm` takes some 4 seconds there, so a small C++ program is
ready in about 15, two files with Make in about 20, and CMake's first look at
the compilers takes more than a minute. How much memory larger programs take
has not been measured.

`test/run_leptos_tests.sh` runs the pack's own programs with LeptOS's own C
library in the simulator: they compile and link C, C++23 (format, ranges,
threads, exceptions, files), assembly, and SDL's and the intrinsics' headers;
with link-time optimization, from response files and from a library; and the
results run there too.

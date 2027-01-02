# Ninja for LeptOS

Ninja 1.13.2, built with `ports/clang` as a pack, `ninja.lapp`: runs the
commands a `build.ninja` file lists, and only those whose files changed. CMake
writes such files. Once the pack is installed, type `ninja`.

```sh
./build.sh          # fetch, patch, build: ninja.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install ninja.lapp
```

## Use

```sh
cmake -G Ninja -S . -B build        # with the packs of cmake and a compiler
ninja -C build
ninja -C build -t targets           # what there is to build
ninja -C build -d explain           # why it builds something
```

## How it differs

| | On LeptOS |
|---|---|
| **What changed** | RatFS, the system disk, keeps no file times: every file there is from 1970, and upstream's Ninja would never notice an edit. This one remembers a hash of each such file in `.ninja_times`, in the build folder, and takes a file as changed when its contents are. Without that file it builds everything again. On ext2 it goes by the times, as upstream |
| `touch` | on RatFS changes nothing, so nothing is built again for it. Delete the output instead |
| **Speed** | on RatFS each run reads all files the build depends on |
| `-j` | at most 20: each command takes one of a program's 32 descriptors. As there is one CPU, the default is fewer |
| **Long commands** | a program starts with at most 64 arguments and 4096 bytes, environment included. Ninja says so when a command is longer; response files (`rspfile`) are the way around it |
| `-l` | has no effect: LeptOS tells no load average |

## Tests

On LeptOS 2027.1 itself it built a C++ program of two files with clang. The program of the pack itself is tested:

- `test/run_host_tests.sh` runs it on Linux or WSL, on a C library that shows no
  file times: 30 checks of real builds, with files edited, deleted and
  written again with the same contents.
- `test/run_leptos_tests.sh` runs it with LeptOS's own C library in the
  simulator: 8 checks. The simulator can't start commands from a LeptOS
  program the way Ninja does, so there it plans builds but runs none.

# NASM for LeptOS

NASM 3.02, built with the devkit as a pack, `nasm.lapp`: an assembler for x86,
16, 32 and 64-bit, and `ndisasm`, its disassembler. Once the pack is installed,
type `nasm`; the other one is `/apps/nasm/bin/ndisasm`.

```sh
./build.sh          # fetch, patch, build: nasm.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install nasm.lapp
```

On LeptOS itself, `devkit install nasm` builds and installs it
(`build-leptos.sh`).

## Use

```sh
nasm -f elf64 -o hello.o hello.asm      # for LeptOS programs
clang -o hello hello.o                  # link it (ports/clang-native)
nasm -f bin -o boot.bin boot.asm        # just the bytes
nasm -f elf64 -l hello.lst hello.asm    # with a listing
/apps/nasm/bin/ndisasm -b 64 code.bin
```

## How it differs

| | On LeptOS |
|---|---|
| **Stack** | 8 MB: deeply nested macros need it |
| `%pragma` | upstream's 3.02 crashes on a `%pragma` with a single word. Corrected here |

## Tests

On LeptOS itself, the NASM built there makes the same files as one built on the PC.
`test/run_leptos_tests.sh` runs the pack's own programs with LeptOS's
own C library in the simulator: some 360 of NASM's test sources, each in two
formats, beside the same NASM built for the PC. Every file, listing, message and
disassembly is the same.

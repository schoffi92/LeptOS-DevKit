# hexyl for LeptOS

hexyl 0.17.0, built with `ports/rust` as a pack, `hexyl.lapp`: shows the bytes of
a file, coloured by kind (zero, printable, space, other). Once the pack is
installed, type `hexyl`.

```sh
./build.sh          # fetch, patch, build: hexyl.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install hexyl.lapp
```

## Use

```sh
hexyl file.bin
hexyl -n 256 file.bin           # the first 256 bytes
hexyl -s 1KiB -n 64 file.bin    # 64 bytes from 1024 on
hexyl -i file.bin               # as a C array
```

## How it differs

| | On LeptOS |
|---|---|
| | nothing: only the versions of two libraries were changed |

## Tests

On LeptOS 2027.1 itself the pack was installed, and it showed a file. The program of the pack itself is
tested, not a build for the PC:

- `test/run_host_tests.sh` runs it on Linux or WSL, on a C library that behaves
  as LeptOS's (`ports/rust/test/shim`): hexyl's own tests (41), with one CPU
  and with 12.
- `test/run_leptos_tests.sh` runs it with LeptOS's own C library in the
  simulator: 9 checks.

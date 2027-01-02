# ripgrep for LeptOS

ripgrep 16.0.0, built with `ports/rust` as a pack, `ripgrep.lapp`: searches
files and folders for text or a regular expression. Once the pack is installed
it is `/apps/ripgrep/bin/rg` (packs are not on `PATH`: only a program named
like its pack starts by its name alone). PCRE2 is in it, so `-P`
works.

```sh
./build.sh          # fetch, patch, build: ripgrep.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install ripgrep.lapp
```

## Use

```sh
alias rg=/apps/ripgrep/bin/rg           # if your shell has aliases
rg needle                               # here and in the folders below
rg -i 'colou?r' ~/Documents             # upper or lower case
rg -tc -n 'fs_stat\(' ~/src             # only in C files, with line numbers
rg -l needle | wc -l                    # how many files
rg -P '(?<=id=)\d+' access.log          # PCRE2: lookbehind and such
```

It leaves out hidden files, binary files and what `.gitignore` and `.ignore`
name; `-uuu` searches everything. `rg --help` tells all of it. Options for
every run go into a file that `RIPGREP_CONFIG_PATH` names.

## How it differs

| | On LeptOS |
|---|---|
| **Threads** | one, as there is one CPU. `-j` can ask for up to 8, or 3 with `-z` and `--pre`: a program has 32 descriptors, and more threads would run out of them |
| **Memory maps** | none, `--mmap` changes nothing: LeptOS would read the whole file into memory. ripgrep reads piece by piece, so a match in a binary file is reported as `binary file matches`, where other systems may show the line |
| `-P` | PCRE2 compiles patterns to machine code, as elsewhere. LeptOS gives no memory that is writable and executable at once, so PCRE2 writes the code first and then makes it executable (its `SLJIT_WX_EXECUTABLE_ALLOCATOR`) |
| `-z` | starts `gzip`, `xz` and so on: only what is installed works |
| `--sort modified` and its kin | RatFS, the system disk, keeps no file times: no order there |
| **Its own output** | `rg x > out` leaves `out` out of the search. LeptOS tells only 16 bits of an open file's number, so ripgrep compares the length too. A file that has both in common with `out` would be left out as well: very unlikely, but possible |

## Tests

On LeptOS 2027.1 itself the pack was installed, and it searched a file. The program of the pack itself is
tested, not a build for the PC:

- `test/run_host_tests.sh` runs it on Linux or WSL, on a C library that behaves
  as LeptOS's (`ports/rust/test/shim`): ripgrep's own tests (377), with one CPU
  and with 12, and checks of what is in the table above. Left out are 8 of
  upstream's, for memory maps.
- `test/run_leptos_tests.sh` runs it with LeptOS's own C library in the
  simulator: 19 checks. Not tried there: `-z` and `--pre`.

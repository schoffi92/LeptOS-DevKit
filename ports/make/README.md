# GNU make for LeptOS

GNU make 4.4.1, built with the devkit as a pack: `make.lapp`, with
`bin/make` in it. Once the pack is installed, run it from a shell as
`/apps/make/bin/make` (packs are not on `PATH`).

```sh
./build.sh          # fetch, patch, build: make.lapp (on Linux or WSL)
./build.sh clean
pkg install make.lapp
```

## What works

Everything make does in a POSIX shell's world: rules, pattern rules,
functions, `include`, `$(shell ...)`, recursive `$(MAKE)`, parallel jobs
(`-j`), `--output-sync` and remaking makefiles. Commands run through
`/bin/sh -c`, as anywhere. `load` is built in: make exports its `gmk_*`
API and LeptOS has `dlopen`, so a `leptos-cc -shared` object should load.
That hasn't been tried. On LeptOS itself, simple makefiles and the
devkit's examples have been built with it.

It also builds on LeptOS, without a make there: `build-leptos.sh`
compiles it with one `leptos-cc` command and `config-leptos.h`, the
`config.h` that configure would make (`ports/README.md`).

## How it differs

| Make wants | On LeptOS |
|---|---|
| `fork` and `exec` for each command | `posix_spawn`, which make prefers when configure finds it. LeptOS has `fork` and `exec` too, which make uses to re-run itself after remaking a makefile |
| `mkfifo` for the jobserver | there: `-j` uses a FIFO, make 4.4's default |
| `pselect` to wait for a job token | `read` interrupted by `SIGCHLD` (make's fallback) |
| `confstr(_CS_PATH)`, the `PATH` when there is none | the patch: `/bin` |
| `DT_LNK` (`glob`) | the patch: left out; LeptOS's `readdir` gives only `DT_REG` and `DT_DIR` |
| `getloadavg` (`-l`) | none: make warns that it can't enforce `-l`, and ignores it |
| a main stack of some megabytes | 16 KiB unless a program asks: the patch asks for 1 MiB (`posix_stack_size`) |

The build passes `-DPOSIX`, make's own switch for a POSIX system, which
configure doesn't set: with it make blocks its fatal signals with
`sigprocmask`. `leptos.patch` holds the source changes (`src/job.c`,
`src/main.c`, `lib/glob.c`).

## Tests

LeptOS can't run make's test suite (it is Perl), and the simulator runs
only Lua apps. `test/run_host_tests.sh` runs the suite on Linux or WSL
instead. It builds make with the patch and tells configure there is no
`pselect` or `confstr`, as on LeptOS, so make runs commands with
`posix_spawn` and waits for job tokens the way it will there. Every test
passes except `features/exec` (3 tests). That test fails the same way
without the patch whenever make runs commands with `posix_spawn` on Linux.

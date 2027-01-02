# Rust for LeptOS

Rust 1.101.0 with a new target, `x86_64-unknown-leptos`: a toolchain on
Linux or WSL that cross-compiles Rust programs for LeptOS, with all of
`std` (threads, files, processes, TCP and UDP, panics that unwind,
backtraces with names and lines). It's not a pack: rustc stays on the
build machine, and what it makes goes into packs.

```sh
./build.sh                          # fetch, patch, build: dist/
./leptos-cargo build --release      # target/x86_64-unknown-leptos/release/
./build.sh clean
```

`build.sh` builds rustc and `std`, but not LLVM (it takes the Rust
project's own build of it). It needs about 8 GB; in WSL,
`WORK=~/rust-build ./build.sh` is much faster than a folder on a Windows
drive.

A program is an ELF executable for LeptOS with interpreter `/lib/ld.so`
that needs only `libc.so.2`. It's linked by this machine's `ld`, with the
devkit's `crt1.o` and `libc.so`, which `dist/` has a copy of. After a new
devkit snapshot run `build.sh` again: the copies are renewed.

## Writing programs

- **C libraries** of the devkit are found: `#[link(name = "z")]`, or
  `-lz` from a build script. Build scripts that compile C with the `cc`
  crate use `bin/leptos-cc` (C++: `bin/leptos-c++`, programs only).
- **Shared objects** (`crate-type = ["cdylib"]`), so C modules for Lua,
  have a `std` of their own inside. Let no panic out of an `extern "C"`
  function: catch it (`std::panic::catch_unwind`), or the program ends.
- **The `libc` crate** has to be the port's copy (0.2.191, `dist/libc`).
  `leptos-cargo` puts it in place of the one from crates.io, and
  `Cargo.lock` then names it without a source. If the lock file has an
  older one: `./leptos-cargo update -p libc --precise 0.2.191`.
- **Crates** that only use `std` or `core` need nothing: serde_json, regex,
  rayon and clap were tried and run; ureq (without TLS) and chrono pass
  `cargo check`. Those that call the system themselves have to learn
  LeptOS first: `getrandom` (so `rand`), `mio` and `socket2` (so `tokio`)
  and `rustix` (so `crossterm`) don't build yet.
  `crates/` has patches for some (`argmax`, `pcre2-sys`, `same-file`,
  `terminal_size`, so clap's `wrap_help`): `leptos-crates` fetches the
  ones your `Cargo.lock` has, and patches them:

  ```sh
  leptos-crates patch Cargo.lock /tmp/crates
  leptos-cargo --config /tmp/crates/config.toml build --release
  ```
- **File numbers** (`MetadataExt::ino`) have 16 bits: two files of one disk
  can have the same. Compare paths (`fs::canonicalize`) to know a file
  again. The patched `same-file` (so `walkdir`) does.
- **Descriptors:** a program has 32. A thread that starts a command and
  reads its output needs seven for a moment.
- **A pack of somebody's Rust program:** `port.sh`, `test/program.sh` and
  `test/simulator.sh` have what is the same for all; see `../ripgrep` and
  `../fd`.
- **Stacks:** the main thread has 1 MiB. For another size:
  `#[unsafe(no_mangle)] pub static posix_stack_size: usize = 4 << 20;`.
  A thread has 1 MiB as well, and that is real memory from the start:
  with many threads ask for less (`thread::Builder::stack_size`). A
  stack that overflows ends the program without Rust's message.
- `#[cfg(target_os = "leptos")]` is true, and `cfg(unix)`.

## How it's made

- `leptos.patch` (to Rust's own files): the target in rustc's list,
  `leptos` in the places where `std` and `backtrace` choose by system, the
  `libc` crate, and LLVM's libunwind.
- `files/` (new files): the target
  (`compiler/rustc_target/src/spec/targets/x86_64_unknown_leptos.rs`),
  `std::os::leptos`, how `backtrace` finds the program, the `libc` crate's
  `unix/leptos`, and `bootstrap.toml` for `x.py`.
- `mkdefs.py` makes the `libc` crate's constants again from the devkit's
  headers, and the assertions about its structs that `test/checks` is
  compiled with. `mkpatch.sh` makes `leptos.patch` from a changed source.

## How it differs

| Rust wants | On LeptOS |
|---|---|
| weak imports of functions the libc may lack | `ld.so` refuses to load a program that imports a name `libc.so.2` doesn't have, a weak one too: `std` has none. A call of a function that isn't there fails when linking |
| `dl_iterate_phdr` to find unwind tables | none: libunwind and `backtrace` read the program's own headers (`__ehdr_start`), so each program and each shared object unwinds its own code. Backtraces have names in programs, not inside a shared object |
| the 0 that ends `.eh_frame` (from `crtend.o`) | LeptOS links none: libunwind goes by the linker's index only |
| `/proc/self/exe` | `env::current_exe` goes by `argv[0]`: as a path, else in `PATH`, `/bin` and the packs. It's wrong if the caller passed something else |
| `fchmod`, `fchown`, `flock`, `chroot` | `File::set_permissions`, `os::unix::fs::fchown`, `File::lock` and `chroot` give `Unsupported`; `fs::set_permissions`, `chown` and `fs::copy` go by path |
| `openat` and the other `*at` calls | `fs::remove_dir_all` goes by name and doesn't follow links, but isn't safe against someone swapping a folder for a link meanwhile |
| `d_type` for links | it says `DT_REG`: `DirEntry::file_type` asks `lstat` |
| 32-bit user and group IDs | 16 bits: `chown` refuses larger ones instead of cutting them |
| `setgroups` | none: `CommandExt::groups` with a group is an error |
| `posix_spawn` with a folder to start in | not there: `Command::current_dir` goes by `fork` and `exec` |
| `gethostname` | `uname` |
| Unix sockets, IPv6 | LeptOS has none: errors at run time |

## Tests

On LeptOS 2027.1 itself four Rust programs were installed and did one
small job each: ripgrep, fd, bat and hexyl. `test/checks` and the cdylib
have not run there. The tests run the very files LeptOS would run, on
Linux or WSL: `test/shim` is a `libc.so.2` that takes LeptOS's calls, with
LeptOS's types, sizes and numbers (its half that the program sees is
compiled with the devkit's headers), and does them with Linux's. It
keeps LeptOS's limits: 63 threads, 32 descriptors, the main thread's
stack. It shows that the port fits LeptOS's ABI as the headers tell it,
not how LeptOS's kernel behaves.

- `test/run_host_tests.sh`: every import is in LeptOS's `libc.so`, every
  relocation is one its `ld.so` does, the `libc` crate's structs are the
  headers'; then `test/checks` (memory, threads, thread-locals, panics and
  backtraces, files, processes, network, time, environment) and
  `test/cmod`, a cdylib loaded with `dlopen`. All pass.
- `test/run_std_tests.sh`: `std`'s own tests. All pass but two:
  `fchmod_works` (LeptOS has no `fchmod`) and
  `exitstatus_debug_display_tests` (it expects no "(core dumped)" in a
  text). The limits on threads and descriptors are lifted for it.

`test/checks` is also the program to try next on LeptOS itself:
`cd test/checks && ../../leptos-cargo build --release`.

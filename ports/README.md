# Ports

Programs and libraries by others, built for LeptOS. `build.sh` in each
folder builds it on Linux or in WSL; some also build on LeptOS itself.

| Port | What it is | On LeptOS |
|---|---|---|
| `make` | GNU make | yes |
| `sqlite` | the `sqlite3` shell (and, on the PC, the library) | yes |
| `quickjs-ng` | QuickJS, a JavaScript interpreter | yes |
| `luajit` | LuaJIT: Lua 5.1 with a just-in-time compiler | yes, on a LeptOS from 28 December 2026 on |
| `rsync` | copies files and folders, sends only what changed | yes |
| `dropbear` | an SSH server and client | yes |
| `ncurses` | the terminal library, and `tput` | yes |
| `nano` | an editor for the terminal | yes, needs `ncurses` |
| `nasm` | an assembler | yes |
| `xz` | packs and unpacks `.xz` files | yes |
| `vim` | an editor | yes, needs `ncurses` |
| `cpython-3.13` | Python | yes, needs `ncurses`; some 5 minutes |
| `vnc`, `vncview` | a VNC server and a viewer (on the PC, `vnc/build.sh` makes both) | yes |
| `pdfview` | a PDF reader, on MuPDF | yes; some 4 minutes |
| `schismtracker` | Schism Tracker: makes music from samples and patterns, like Impulse Tracker | yes |
| `jackdaw` | Jackdaw: a digital audio workstation | yes; about a minute |
| `linux` | a small Linux (Alpine) in a virtual machine, in a terminal window | no: it builds a Linux kernel |
| `libuv` | the event loop library | yes |
| `clang`, `libcxx` | C and C++ compilers and the C++ library, for the PC | no: they make programs for LeptOS from there |
| `cmake`, `v8`, `node`, `openal` | programs and libraries in C++ | not yet: they need a C++ compiler (`clang-native`), not tried there |
| `clang-native` | clang and lld that run on LeptOS: a C and C++ compiler | no: needs the PC's `clang` and CMake |
| `ninja`, `7zip` | a build tool and an archiver, in C++ | not yet: not tried with `clang-native` |
| `go`, `micro` | Go, and an editor written in it | no: this Go runs on Linux |
| `rust`, `ripgrep`, `fd`, `bat`, `hexyl` | Rust, and tools written in it: search, and showing files | no: this Rust runs on Linux |

## Building on LeptOS

Every port and example with a build has a `leptos.json`, which LeptOS's devkit reads:

```json
{
  "format": 1,
  "title": "GNU make",
  "description": "Runs the commands a Makefile gives.",
  "gives": "pack",
  "on_leptos": true,
  "needs": [],
  "source": { "url": "https://...tar.gz", "sha256": "..." },
  "patches": ["leptos.patch"],
  "build": ["sh", "build-leptos.sh"],
  "pack": "make.lapp"
}
```

| Field | |
|---|---|
| `format` | 1. A devkit that knows only older formats leaves the entry out |
| `title`, `description` | for the list, one line each |
| `gives` | `pack`, `library` or `tools` |
| `on_leptos` | whether it builds there. When `false`, `why` says why not, and the fields below are left out |
| `prefix` | `true`: the build follows `PREFIX`, see below. May be left out |
| `needs` | ports to build and install first, by folder name |
| `source` | the release to fetch, `.tar.gz`, `.tar.bz2` or `.tar.xz`, and its SHA-256. Left out when the source is in the folder |
| `patches` | applied to the source, in this order |
| `build` | the command, as a list of words, run in the entry's folder |
| `pack` | the app pack it leaves there |

By hand, on LeptOS, in the entry's folder:

```sh
curl -fLO <url>
sha256sum <file>                       # must be the one in leptos.json
mkdir upstream && tar -xf <file> -C upstream --strip-components=1
(cd upstream && patch -p1 < ../leptos.patch)
PACK_KEY=~/.config/leptos/pack.key sh build-leptos.sh
sudo pkg install make.lapp
```

The examples are built with make (`chess-teacher` with `HOSTCC=cc` too),
which must be on `PATH` (`/apps/make/bin`): `make DEVKIT= lapp`. The empty
`DEVKIT` makes them use LeptOS's own `/bin/leptos-cc` and `/bin/mkpack`.

A `build-leptos.sh` can count on `sh`, `leptos-cc` (TinyCC: C only), `ar`,
`strip`, `mkpack`, `pkg-config`, `awk`, `sed`, `patch` and the usual file
commands. It writes only in its own folder and ends with an error if
anything failed (`set -e`).

**Into the system.** `devkit install --system nano` on LeptOS (from 30
December 2026 on) puts a port's files into `/usr/local` instead of an app
in `/apps`, and `devkit remove nano` takes them out again. It works for
ports with `"prefix": true`. Such a build must

- use `$PREFIX`, when it is set, wherever the finished program names its
  own folder: `P=${PREFIX:-/apps/nano}`;
- make its pack as always. The devkit unpacks it into `/usr/local`, so
  every path in it begins with `bin/`, `sbin/`, `lib/`, `include/`,
  `share/` or `etc/`;
- take what it needs from `$(where ncurses)` (`leptos.sh`), which is
  `/apps/ncurses` or `/usr/local`.

Dropbear has no `prefix`: as a daemon it starts from its app.

**Many files.** A command line on LeptOS holds 64 words, and TinyCC
compiles one file at a time. `leptos.sh` has what a larger build needs:
`compile` (a list of files, four at a time), `archive`, and
`check_leptos_cc`, which stops with a plain message on a LeptOS whose
compiler is too old (before 28 December 2026).

**What `configure` writes** is kept in the repository, as
`config-leptos.h` (and `ncurses/generated/`): `configure` itself is not
run on LeptOS. After a new version of the port, a change of its patch or
options, or a new devkit, run on Linux or WSL (`mk-leptos.sh` says for which ports):

```sh
ports/ncurses/build.sh && ports/mk-leptos.sh ncurses
```

**The list of sources**, `sources-leptos.txt` or a list in
`build-leptos.sh`, is kept by hand: a new version of the port may have other
files. A missing one shows when linking.

**On the PC**, every `build.sh` sources `deps.sh` (or `port.sh`, which does):

- `fetch`, `fetch_tar` and `fetch_git` download, and stop if the file or
  commit is not the one the port was made for. A new version of a port needs
  its new SHA-256 there; compare it with what the project publishes.
- `use_port ncurses ports/ncurses/dist/lib/libncursesw.a` builds another port
  first if its result is missing, or made for another LeptOS C library or
  another state of that port. `need_port` only says so (clang, Rust: they
  take long). Without this, a program would take over the old library and
  go wrong on LeptOS.
- `fresh NAME FOLDER` empties a build folder that was made for another LeptOS,
  and `port_made NAME` says that a port's results are complete.

So after `./refresh.sh` (a new LeptOS version), run the `build.sh` of each
port again: what has to be built again is.

`check-leptos.py` checks every `leptos.json`; with `--fetch` it also
downloads the sources and compares their SHA-256.

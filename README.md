# LeptOS devkit

Everything needed to write apps for LeptOS 2027.1 (Whisker) on a Linux machine (or
Windows with WSL): the header files and libraries to build C programs
against, the tools that make app packs, documents, and templates to start
from. Apps are written in Lua or in C.

| Folder | What is in it |
|---|---|
| `bin/` | `leptos-cc` (compile and link a C program for LeptOS with this machine's gcc), `lapp-new` (start an app from a template), `mkpack` (make an app pack), `packkey` (make a key to sign packs), `leptos-sim` and `leptos-sim.cmd` (run a Lua app, or its tests, in the simulator, on Linux or Windows), `leptos-test` and `leptos-test.cmd` (drive a LeptOS in a virtual machine for tests: `docs/testing.md`) |
| `sim/` | the LeptOS simulator, for Linux (`sim/linux`) and Windows (`sim/windows`): LeptOS's programs built for the PC, and the simulated machine's first disk (`docs/simulator.md`) |
| `include/` | the C headers: the C library (newlib), POSIX (`leptos/`), LeptOS (`gfx.h`, `image.h`, `audio.h`, `audiodec.h`, `libintl.h`, `rat/`, and the rest in `lept/`), the OpenSSL subset (`openssl/`), and every other library's: libcurl, zlib, libpng, libjpeg, WebP, FreeType (`freetype2/`), Ogg and Vorbis, Lua, cJSON, libffi, Monocypher, libtcc, expat, libgame (`lgame.h`), libdaemon (`ldaemon.h`), SDL 2 (`SDL2/`), OpenGL (`GL/`, `KHR/`), FFmpeg (`libavcodec/`, `libavformat/`, ...), dav1d (`docs/libraries.md`) |
| `lib/` | the shared libraries of `/lib` and the start code, to link against; `lib/pkgconfig`, their pkg-config files |
| `cmake/` | `leptos.cmake`, a CMake toolchain file |
| `lua/` | the Lua documentation, Markdown and HTML: the modules (`lua_api.md`) and writing a Lua app (`lua-apps.md`) |
| `licenses/` | the licences of other people's work in this folder and in LeptOS; `README` lists them. Your own programs may have any licence (`licenses/LeptOS.txt`, the exception), and the templates are yours to use |
| `docs/` | the other documents, Markdown and HTML: getting started, the simulator, C apps, the libraries (with pkg-config and CMake), LeptOS compared with Linux and Windows, the C API, POSIX on LeptOS (compared with macOS, FreeBSD and Linux), the pack manifest, pack keys, TinyCC on LeptOS, form dialogs, file types, threads, virtual machines, smooth drawing and text layout, documents, spreadsheets, mail, calendars, printing, SDL 2, OpenGL, FFmpeg, screenshots, the desktop's keys, game pads, making and porting games, daemons, the Software Center (`docs/software-center.md`: installing apps and updates from sources, and publishing one), testing in a virtual machine (`docs/testing.md`), shared libraries (a pack's own, library packs) |
| `templates/` | small apps to start from: `c-console`, `c-libapp` (a program with a shared library of its own), `c-window`, `c-mgf`, `c-opengl`, `c-game`, `c-daemon`, `c-soundcard` (a sound card in software, with an effect), `lua-app` (a Lua app in parts, with tests), `lua-cmodule` (a Lua app with a C module), `lua-window`, `lua-mgf`, `lua-terminal`, `lua-game` |

Start with `docs/getting-started.md` (or open `docs/getting-started.html`
in a browser).

## If you cloned this repository

`lib/`, `sim/`, `bin/mkpack` and `bin/packkey` are programs that LeptOS's own
build makes, and not in git. They have to be of the LeptOS version that
`VERSION` names. In the LeptOS source, `make devkit` makes a folder `devkit/`;
then, here:

    ./refresh.sh ../leptos/devkit

That folder can also be used as it is: it has all but the ports, the examples
and C++. After a new LeptOS version, run `./refresh.sh` again with its devkit.

## Quick start

A Lua app with a window:

    bin/lapp-new lua-window counter    # here, or in any other folder
    cd counter && make lapp            # counter.lapp
    make run                           # tried on this PC, in the simulator

A C app with a window:

    bin/lapp-new c-window paint2 "Paint Two"
    cd paint2 && make && make lapp     # paint2, then paint2.lapp

On LeptOS, as root: `pkg install counter.lapp`, then `applaunch counter`.

## What you need

- For Lua apps: nothing but this folder (and `make`). The simulator
  shows its screen in a window on Linux's desktop (X11 or Wayland), or on
  Windows; on Windows 10's WSL, run the Windows one
  (`LEPTOS_SIM_HOST=windows make run`, `docs/simulator.md`).
- For C apps: also `gcc` (or `clang`), `ld` and `strip` for x86-64, as any
  Linux has them (`sudo apt install build-essential`). No cross-compiler:
  `leptos-cc` gives gcc LeptOS's headers and libraries instead of the
  machine's own.
- For a Lua app's modules in C: `gcc`, as for C apps; for the Windows
  simulator also MinGW-w64, in WSL (`docs/simulator.md`, "Modules in C").
- On LeptOS itself, `/bin/tcc` compiles C programs too (`docs/tinycc.md`).

This devkit is made by the LeptOS build (`make devkit`), so it matches the
system it was built with. A new LeptOS release comes with a new devkit.

## License

MIT ([LICENSE](LICENSE)), but for LeptOS's own headers, libraries and tools,
which are LeptOS's (GPL-2.0-or-later, with an exception: your programs may
have any license), and some of the examples. The ports and the headers of
other projects keep their own licenses: [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

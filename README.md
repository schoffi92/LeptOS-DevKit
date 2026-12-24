# LeptOS devkit

Everything needed to write apps for LeptOS 2027.1 (Whisker) on a Linux machine (or
Windows with WSL): the header files and libraries to build C programs
against, the tools that make app packs, documents, and templates to start
from. Apps are written in Lua or in C.

| Folder | What is in it |
|---|---|
| `bin/` | `leptos-cc` (compile and link a C program for LeptOS with this machine's gcc), `leptos-c++` (the same for C++, with libc++: `docs/cpp.md`), `leptos-clang` and `leptos-clang++` (the same with the devkit's own clang 23 and libc++ 23, once `ports/clang/build.sh` has built them), `lapp-new` (start an app from a template), `mkpack` (make an app pack), `packkey` (make a key to sign packs), `leptos-sim` and `leptos-sim.cmd` (run a Lua app, or its tests, in the simulator, on Linux or Windows) |
| `sim/` | the LeptOS simulator, for Linux (`sim/linux`) and Windows (`sim/windows`): LeptOS's programs built for the PC, and the simulated machine's first disk (`docs/simulator.md`) |
| `include/` | the C headers: the C library (newlib), POSIX (`leptos/`), C++'s (`c++/v1`, once `ports/libcxx/build.sh` has built libc++), LeptOS (`gfx.h`, `image.h`, `audio.h`, `audiodec.h`, `libintl.h`, `rat/`, and the rest in `lept/`), the OpenSSL subset (`openssl/`), and every other library's: libcurl, zlib, libpng, libjpeg, WebP, FreeType (`freetype2/`), Ogg and Vorbis, Lua, cJSON, libffi, Monocypher, libtcc, libgame (`lgame.h`), libdaemon (`ldaemon.h`), SDL 2 (`SDL2/`), OpenGL (`GL/`, `KHR/`), FFmpeg (`libavcodec/`, `libavformat/`, ...), dav1d (`docs/libraries.md`) |
| `lib/` | the shared libraries of `/lib` and the start code, to link against; `lib/pkgconfig`, their pkg-config files |
| `cmake/` | `leptos.cmake`, a CMake toolchain file |
| `lua/` | the Lua documentation, Markdown and HTML: the modules (`lua_api.md`) and writing a Lua app (`lua-apps.md`) |
| `docs/` | the other documents, Markdown and HTML: getting started, the simulator, C apps, C++ (`cpp.md`), the libraries (with pkg-config and CMake), LeptOS compared with Linux and Windows, the C API, the pack manifest, pack keys, TinyCC on LeptOS, form dialogs, file types, threads, SDL 2, OpenGL, FFmpeg, screenshots, the desktop's keys, game pads, making and porting games, daemons, shared libraries (a pack's own, library packs), POSIX on LeptOS compared with macOS, FreeBSD and Linux (`posix.md`) |
| `templates/` | small apps to start from: `c-console`, `c-libapp` (a program with a shared library of its own), `c-window`, `c-mgf`, `c-opengl`, `c-game`, `c-daemon`, `lua-app` (a Lua app in parts, with tests), `lua-cmodule` (a Lua app with a C module), `lua-window`, `lua-mgf`, `lua-terminal`, `lua-game` |

Start with `docs/getting-started.md` (or open `docs/getting-started.html`
in a browser).

## Quick start

A Lua app with a window:

    bin/lapp-new lua-window counter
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
- On LeptOS itself, `/bin/tcc` compiles C programs too (`docs/tinycc.md`).

This devkit is made by the LeptOS build (`make devkit`), so it matches the
system it was built with. A new LeptOS release comes with a new devkit.

# LeptOS devkit

Everything needed to write apps for LeptOS 2027.1 (Whisker) on a Linux machine (or
Windows with WSL): the header files and libraries to build C programs
against, the tools that make app packs, documents, and templates to start
from. Apps are written in Lua or in C.

| Folder | What is in it |
|---|---|
| `bin/` | `leptos-cc` (compile and link a C program for LeptOS with this machine's gcc), `lapp-new` (start an app from a template), `mkpack` (make an app pack), `packkey` (make a key to sign packs) |
| `include/` | the C headers: the C library (newlib), POSIX (`leptos/`), LeptOS (`gfx.h`, `image.h`, `audio.h`, `audiodec.h`, `rat/`), and zlib, Lua, cJSON, WebP, libffi, Monocypher, SDL 2 (`SDL2/`), OpenGL (`GL/`, `KHR/`), FFmpeg (`libavcodec/`, `libavformat/`, ...), dav1d |
| `lib/` | the shared libraries of `/lib` and the start code, to link against |
| `lua/` | the Lua documentation, Markdown and HTML: the modules (`lua_api.md`) and writing a Lua app (`lua-apps.md`) |
| `docs/` | the other documents, Markdown and HTML: getting started, C apps, the C API, the pack manifest, pack keys, TinyCC on LeptOS, form dialogs, file types, threads, SDL 2, OpenGL, FFmpeg, screenshots, the desktop's keys |
| `templates/` | small apps to start from: `c-console`, `c-window`, `c-opengl`, `lua-window`, `lua-terminal` |

Start with `docs/getting-started.md` (or open `docs/getting-started.html`
in a browser).

## Quick start

A Lua app with a window:

    bin/lapp-new lua-window counter
    cd counter && make lapp            # counter.lapp

A C app with a window:

    bin/lapp-new c-window paint2 "Paint Two"
    cd paint2 && make && make lapp     # paint2, then paint2.lapp

On LeptOS, as root: `pkg install counter.lapp`, then `applaunch counter`.

## What you need

- For Lua apps: nothing but this folder (and `make`).
- For C apps: also `gcc` (or `clang`), `ld` and `strip` for x86-64, as any
  Linux has them (`sudo apt install build-essential`). No cross-compiler:
  `leptos-cc` gives gcc LeptOS's headers and libraries instead of the
  machine's own.
- On LeptOS itself, `/bin/tcc` compiles C programs too (`docs/tinycc.md`).

This devkit is made by the LeptOS build (`make devkit`), so it matches the
system it was built with. A new LeptOS release comes with a new devkit.

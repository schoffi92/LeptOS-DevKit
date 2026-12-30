# Getting started

An app for LeptOS is a *pack*: one `.lapp` file holding the program (or
Lua script), its files, and a `manifest.json` saying what it is and how to
start it. You make the pack on your Linux machine with this devkit, copy
it to LeptOS, and install it there with `pkg install`.

## 1. Choose Lua or C

| | Lua | C |
|---|---|---|
| Runs on | LeptOS's `/bin/lua` (Lua 5.5) | the machine directly |
| You need | this devkit | this devkit and gcc |
| Can use | the modules `gfx`, `term`, `zip`, `sys`, `audio` and the Lua standard library | the C library, POSIX, and every library in `/lib` |
| Good for | small tools, games, anything with a simple window | speed, existing C code, the full system |

The Lua modules are in `lua/lua_api.md`; the C libraries in
`docs/gfx_api.md`.

## 2. Start from a template

    bin/lapp-new <template> <name> ["Title"]

| Template | |
|---|---|
| `lua-window` | a Lua script with a window: a button, a count, keys |
| `lua-terminal` | a Lua script in a Terminal window, reading every key |
| `lua-app` | a Lua app in parts (`main.lua`, `src/`), on `require "app"`, with unit tests (`make test`) |
| `lua-cmodule` | a Lua app with a module of its own written in C (`lib/lua/fast.so`), which the simulator runs too |
| `c-window` | the same window app in C |
| `lua-mgf` | a notepad in Lua on MGF, LeptOS's widgets: menus, an editor, file dialogs |
| `c-mgf` | the same notepad in C (`docs/mgf.md`) |
| `c-console` | a C program in a Terminal window |
| `c-libapp` | a C program with a shared library of its own, in the pack's `lib/` (`libraries.md`) |
| `c-daemon` | a daemon in C, run by the daemon manager (`docs/daemons.md`) |
| `c-soundcard` | a sound card in software: raw and with an echo, for other programs or to listen to (`docs/sound.md`) |
| `c-opengl` | a C program drawing with OpenGL 1.1 in an SDL 2 window |
| `lua-game` | a game in Lua: catch the falling stars, with keys or a pad, achievements and a best score (`docs/porting-games.md`) |
| `c-game` | the same game in C, on SDL 2 and libgame |

The name is the pack's: up to 10 lowercase letters, digits, `-` or `_`.
`lapp-new` makes a folder of that name with the source, the manifest and
a Makefile. Put the devkit's `bin/` on your `PATH` to call it from
anywhere.

## 3. Build the pack

    cd <name>
    make            # C only: the program
    make lapp       # <name>.lapp

`make lapp` signs the pack with your pack key,
`~/.config/leptos/pack.key`, if you have one. A LeptOS you built yourself
already trusts that key (the build made it). To make a key, or to use one
of your own, see `docs/pack_keys.md`.

A Lua app can be tried on this PC first, in the LeptOS simulator:

    make run

It shows a LeptOS screen in a window with your app on it
(`docs/simulator.md`). Then take it to LeptOS.

## 4. Get it onto LeptOS

LeptOS reaches the machine it runs on over the network, at `10.0.2.2`. On
your machine, in the folder with the pack:

    python3 -m http.server 8000

On LeptOS, in a Terminal:

    wget http://10.0.2.2:8000/<name>.lapp

With VirtualBox, the virtual machine's network must be allowed to reach
the host (`VBoxManage modifyvm <vm> --nat-localhostreachable1 on`, with the
machine off). QEMU allows it as it is.

## 5. Install and run

On LeptOS:

    sudo pkg install <name>.lapp
    applaunch <name>

`pkg install` checks the pack (its contents, its signature, the key) and
says why if it refuses. A pack signed by a key LeptOS does not know is
refused; add your public key to `/etc/pkg/keys/` (`docs/pack_keys.md`),
or install it once with `sudo pkg install --allow-untrusted <name>.lapp`.
The App Manager (Settings > Apps) installs packs too.

To try a new version, remove the old one first: `sudo pkg remove <name>`.

## What next

- Change the template: `main.lua` or `main.c`, and `manifest.json`
  (`docs/manifest.md` has every key: arguments, file types, a Terminal
  window).
- Lua: `lua/lua-apps.md`, then `lua/lua_api.md`; scripted tests in the
  simulator: `docs/simulator.md`.
- C: `docs/c-apps.md`, then `docs/mgf.md` (widgets) or `docs/gfx_api.md` (drawing).
- Dialogs laid out in Qt Designer: `docs/form_dialog.md`.
- Threads (`<pthread.h>`, `<semaphore.h>`): `docs/threads.md`.
- SDL 2 (`#include "SDL.h"`, `-lSDL2`): `docs/sdl2.md`.
- The keys the desktop keeps for itself (Alt+Tab, Super+..., PrtSc), which
  your app never receives: `docs/desktop.md`. Screenshots from a program:
  `docs/screenshots.md`.
- OpenGL 1.1 and GLU (`<GL/gl.h>`, `<GL/glu.h>`, `-lGL -lGLU`), in an SDL
  window (`SDL_WINDOW_OPENGL`) or a gfx window (`<GL/lept.h>`): the
  `c-opengl` template.

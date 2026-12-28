# LuaJIT for LeptOS

LuaJIT 2.1 (the `v2.1` branch of 28 November 2026): Lua 5.1 with a
just-in-time compiler and the FFI, as a pack: `luajit.lapp`. It holds

- `bin/luajit`, with its `jit.*` modules (`-jv`, `-jdump`, `-jp`, `-b`);
- `lib/libluajit-5.1.a` and `include/luajit-2.1/`, to put LuaJIT in a
  program of your own.

LeptOS's own Lua (`/bin/lua`, 5.4) and its modules (`gfx`, `mgf`...) are
separate: LuaJIT runs Lua 5.1 programs and does not load them.

```sh
./build.sh          # fetch, patch, build: luajit.lapp (on Linux or WSL)
./build.sh clean
pkg install luajit.lapp
/apps/luajit/bin/luajit file.lua
```

On LeptOS itself, `devkit install luajit` builds and installs it
(`build-leptos.sh`): TinyCC compiles LuaJIT, and assembles the
interpreter that LuaJIT's own tools write.

It needs a LeptOS of 28 December 2026 or later, whose `mmap` takes a
wished address and closes memory again; `build-leptos.sh` says so on an
older one.

## How it differs

| LuaJIT wants | On LeptOS |
|---|---|
| memory for machine code near its own | `mmap` at a wished address, then `mprotect`. LuaJIT writes code and runs it in turns, never both at once (its default, `LUAJIT_SECURITY_MCODE=1`), which is what LeptOS allows |
| to know the system | the patch: `jit.os` is `"POSIX"`; random seeds come from `getentropy` |
| `setitimer(ITIMER_PROF)` for the profiler | LeptOS lacks it; the patch takes LuaJIT's other way, a thread with a timer |
| C compiled with unwind tables | LeptOS's has none: LuaJIT unwinds its own frames (`LUAJIT_NO_UNWIND`). Lua errors work as always; C++ exceptions do not cross Lua |
| a main stack of some size | 16 KiB unless a program asks: the patch asks for 1 MiB (`posix_stack_size`) |
| `/usr/local` for modules | `/apps/luajit`; add your own folders with `LUA_PATH` and `LUA_CPATH` |

A C module is built with
`leptos-cc -shared -fPIC -I/apps/luajit/include/luajit-2.1 -o mod.so mod.c`
and found in the current folder or `LUA_CPATH`.

## Tests

`test/test.lua` checks what depends on the system: loops compiled and
interpreted give the same, thousands of compiled functions, errors and
stack overflow out of compiled code, the FFI with callbacks, `ffi.load`,
memory, the profiler, and `test/mod.c`, a C module. All of them pass on
LeptOS in QEMU, with the pack built there and with the PC's.

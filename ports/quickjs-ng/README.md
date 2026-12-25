# QuickJS-ng for LeptOS

QuickJS-ng 0.18.0, a small JavaScript engine (ES2023, with modules, async
functions, BigInt and the rest), built with the devkit's CMake toolchain
(`cmake/leptos.cmake`). `qjs`, the interpreter and REPL, comes as a pack: `qjs.lapp` (1.2 MB).
It has QuickJS's `qjs:std` and `qjs:os` modules, and `qjs:mgf`, LeptOS's
widgets in JavaScript (`mgf.md`). `build.sh` also builds `qjsc`, the
compiler that turns a script into C, as a LeptOS program (`build/qjsc`),
but it is not in the pack.

```sh
./build.sh            # fetch, patch, build: qjs.lapp (on Linux or WSL)
./build.sh clean
pkg install qjs.lapp
```

Once the pack is installed, run it from a shell as `/apps/qjs/bin/qjs`
(packs are not on `PATH`), or open a `.js` or `.mjs` file from the desktop,
which runs it in a Terminal:

```sh
/apps/qjs/bin/qjs                                   # the REPL
/apps/qjs/bin/qjs script.js
/apps/qjs/bin/qjs /apps/qjs/share/qjs/examples/notes.js   # a notepad in qjs:mgf
```

A window in a few lines:

```js
import * as mgf from "qjs:mgf";

const win = mgf.window("Hello", 320, 160);
win.vbox().button("&Quit").on("clicked", () => mgf.quit());
mgf.run();
```

`mgf.md` is the whole guide to `qjs:mgf`.

## In the pack

| Path | What |
|---|---|
| `bin/qjs` | the interpreter, stripped; needs `libc.so.2` and `libmgf.so.1` |
| `share/qjs/examples/notes.js` | a notepad: a menu bar, open and save, a question before losing work |

## How it differs

| | |
|---|---|
| `os.platform` | `"leptos"` |
| `os.exec` | starts the program with `posix_spawn` (lighter than fork, and the simulator's only way). `uid` and `gid` work for root (`posix_spawnattr_setuser_np`); `groups` throws, as LeptOS has no supplementary groups. `cwd` changes the parent's folder around the spawn, as LeptOS has no `posix_spawn_file_actions_addchdir_np` |
| Stack | 8 MiB (`posix_stack_size`), as `qjs` has on Windows: LeptOS gives 16 KiB to a program that doesn't ask, and QuickJS's own stack limit is 1 MiB. `qjsc` and the C it writes ask for the same |
| Time zone | started from the desktop, a program has no `TZ`, so `qjs` takes the system's zone (as the login greeter does for a session) and `Date` shows local time |

## Files

| File | What |
|---|---|
| `build.sh` | fetches the v0.18.0 tag into `upstream/`, applies the patch, builds `qjs` and `qjsc`, makes `qjs.lapp` (signed with `$PACK_KEY`, default `~/.config/leptos/pack.key`, if it exists: `docs/pack_keys.md`) |
| `leptos.patch` | `CMakeLists.txt`: `-DQJS_LEPTOS_MGF=` builds `quickjs-mgf.c` into `qjs`. `qjs.c`: registers `qjs:mgf`, the stack, the time zone. `qjsc.c`: the stack, in `qjsc` and in what it writes. `quickjs-libc.c`: `os.exec` on `posix_spawn`, `os.platform` |
| `quickjs-mgf.c`, `quickjs-mgf.h` | the `qjs:mgf` module |
| `mgf.md` | its guide |
| `manifest.json` | the pack's manifest |
| `examples/notes.js` | the notepad in the pack |
| `test/` | the `qjs:mgf` tests (below) |

## Tests

`test/run_tests.sh` (after `./build.sh` has fetched and patched `upstream/`)
builds `qjs` for this machine with `quickjs-mgf.c` and `mock_mgf.c`, a
stand-in `libmgf`, under AddressSanitizer and UBSan with QuickJS's own
assertions on, and runs `mgf_test.js`. It makes widgets, fires their
signals, drives lists, trees, menus, dialogs and timers, and checks that
handlers' exceptions come out of `mgf.run()`. At exit, any JS value the
binding leaked fails an assertion.

It tests the binding, not MGF: `qjs` and `notes.js` have not yet run on
LeptOS itself (the simulator runs only Lua).

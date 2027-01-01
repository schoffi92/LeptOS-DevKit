# The app pack manifest

An app for LeptOS ships as a pack, a `.lapp` file. A pack is a zip archive:
`manifest.json` first, then the app's files, then `SHA256SUMS` and its
signature (`signing.md`, "Signed packages"). `mkpack` builds it on the
build machine:

    mkpack myapp.lapp manifest.json bin/myapp=build/myapp share/myapp/logo.png=logo.png

Each `path=file` pair stores a file under that path in the pack. Once
installed (`pkg install myapp.lapp`), the pack is mounted read-only at
`/apps/<name>`, and `applaunch <name>` runs it.

This page describes `manifest.json`.

## Examples

A C program:

```json
{
  "format": 1,
  "name": "paint",
  "version": "1.0",
  "title": "Paint",
  "description": "A simple painting program: brushes, shapes, colours, and BMP files.",
  "company": "LeptOS project",
  "type": "native-app",
  "entry": { "exec": "bin/winpaint", "args": ["0"] },
  "files": [
    { "path": "bin/winpaint", "mode": "0755", "uid": 0, "gid": 0 }
  ],
  "permissions": [],
  "needs": []
}
```

A Lua script, which runs on the system's `/bin/lua`:

```json
{
  "format": 1,
  "name": "calc",
  "version": "1.0",
  "title": "Calculator",
  "description": "A calculator for everyday sums, written in Lua on the gfx module.",
  "company": "LeptOS project",
  "type": "lua-app",
  "entry": { "script": "share/calc/calc.lua", "args": [] },
  "lua": { "version": "5.5", "modules": { "gfx": "1.1" } },
  "files": [
    { "path": "share/calc/calc.lua", "mode": "0644", "uid": 0, "gid": 0 }
  ],
  "permissions": [],
  "needs": []
}
```

## The keys

| Key | Required | What it is |
|---|---|---|
| `format` | yes | `1`. |
| `name` | yes | The pack's name: at most 10 characters, no `/`. It is the mount point (`/apps/<name>`), the name for `applaunch`, and the pack's file name in `/var/lib/pkg`. |
| `version` | yes | At most 15 characters, e.g. `"1.0"`. The signature names it (trusted comment `leptos-pack <name> <version>`). |
| `title` | yes | The name people see: the App Manager, the Terminal window's title, the "open with" dialog. |
| `description`, `company` | yes | Shown by the App Manager. |
| `title[xx]`, `description[xx]` | no | The same in the language `xx`: `"title[de]"`, `"description[hu]"` (`localization.md`). |
| `type` | yes | `"native-app"` (a program in the pack) or `"lua-app"` (a script for `/bin/lua`); for a daemon, `"native-daemon"` or `"lua-daemon"` (`daemons.md`); `"library"` for a library pack, whose `lib/` files `pkg install` puts in `/lib` ("Library packs" below). `applaunch` refuses any other type, daemons and libraries included: the daemon manager runs daemons. |
| `entry.exec` | native-app, native-daemon | The program to run, as a path in the pack (`bin/myapp`). |
| `entry.script` | lua-app, lua-daemon | The script to run, as a path in the pack (`share/myapp/main.lua`). `mkpack` checks that it is in the pack. |
| `entry.args` | no | Arguments, always passed. At most 16, each up to 159 characters. |
| `entry.default_args` | no | Arguments used only when the app is started with none, such as a sample document that a file the user opens replaces. |
| `entry.pick_var`, `entry.pick_paths` | no | `${<pick_var>}` in an argument becomes the first of `pick_paths` that exists. For data the user may have a better copy of: `["${home}/.local/share/myapp/data", "${pack}/share/myapp/data"]`. |
| `terminal` | no | `true`: a text-mode app, run in a new Terminal window. |
| `game` | no | `true`: a game. The Games app lists it, and `applaunch` records each time it is played, how long (`games.md`). |
| `achievements` | no | a game's achievements: the path in the pack of a JSON file that declares them (`porting-games.md`). libgame reads it; the Games app shows them |
| `lua.version` | lua-app, lua-daemon | The Lua it was written for: `"5.5"`. |
| `lua.path` | no | The pack's own module folders, searched by `require` before the system's: `["src", "vendor"]` (`"."` is the pack's top). Without it: `src` and the top. See "Lua apps" below. |
| `lua.modules` | lua-app, lua-daemon | Each module it `require`s, with the version it needs: `{ "gfx": "1.1", "sys": "1.0" }`. See "Lua apps" below. |
| `service` | no (daemons) | A daemon's own file, which `pkg install` writes as `/etc/daemons/<name>.conf`: `{ "user": "guest", "enable": true, "restart": "on-failure", "after": "netd-up" }`, each optional (`daemons.md`, "Packs"). |
| `file_types` | no | Extensions the app opens, with their dot (`[".epub"]`). `open` offers the app for those files (`file_types.md`). |
| `file_arg` | no | `"url"`: hand the file over as a `file://` URL (`file_types.md`). |
| `files` | yes | Every file in the pack, with its `mode` (`"0755"` for a program, `"0644"` otherwise). Write bits are dropped: a pack is read-only. `uid` and `gid` are written as `0` and not used. |
| `needs` | yes | The libraries in `/lib` it needs, which library packs provide: `[{ "lib": "libfoo.so.1", "min": "1.2" }, "lua/vec.so"]`, or `[]`. Each `lib` is a path under `/lib`; `min`, if given, the oldest release that will do. See "Library packs" below. |
| `system` | no | `true`: its files work in `/usr/local` too (`bin/x` as `/usr/local/bin/x`), not only as an app in `/apps/<name>`; the DevKit's Software Center then offers both. For a native-app only. `pkg` always installs it as an app. |
| `permissions` | yes | Written as `[]`. Reserved for later; nothing reads it yet. |

In arguments, `${pack}` becomes the pack's mount point (`/apps/<name>`),
so an app can find its own files without knowing where it lands, and
`${home}` becomes the user's home directory. Arguments given to
`applaunch` (or the file `open` hands over) come after the manifest's.

## How an app is run

`applaunch <name> [args]` asks regd where the pack is mounted, reads its
manifest and runs:

| Type | Command |
|---|---|
| native-app | `/apps/<name>/<exec> <args>` |
| lua-app | `/bin/lua --pack /apps/<name> /apps/<name>/<script> <args>` |
| native-daemon, lua-daemon | not by `applaunch`: the daemon manager, `svcd`, runs `/apps/<name>/<exec> <args>` or `/bin/lua --daemon /apps/<name> /apps/<name>/<script> <args>` (`daemons.md`) |
| either, with `"terminal": true` | `/bin/terminal -T <title> <the command above>` |

The app runs as the user who started it. Its working directory is
whatever its starter's was (the desktop's, from a launcher), so open your
own files through `${pack}` passed in `args` (in C, from `argv`; in Lua,
from `arg`), not by relative paths.

Its environment has `LEPT_APP` (the pack's name) and `LEPT_APP_DIR`
(where the pack is mounted, `/apps/<name>`), for libraries that need to
know which app they serve (libgame).

A native app may carry shared libraries of its own in `lib/`
(`lib/libgreet.so`, listed in `files` with mode `"0644"`): its program
finds them through RUNPATH `$ORIGIN/../lib`, only inside its own pack
(`shared_libraries.md`, "A pack's own libraries"; the devkit's `c-libapp`
template). `mkpack` checks that each library a program or library in the
pack needs is LeptOS's or in the pack: one that is neither is a warning,
an error with `--strict`.

## Library packs

A library pack (`"type": "library"`) carries shared libraries, or Lua
modules, for other packs to use, in its `lib/` folder. `pkg install`
copies each file into `/lib` (`lib/libfoo.so.1.2.0` becomes
`/lib/libfoo.so.1.2.0`, `lib/lua/vec.so` becomes `/lib/lua/vec.so`) and
links a library's soname to it (`/lib/libfoo.so.1 -> libfoo.so.1.2.0`, as
the system's own libraries are). Every path it made is listed in
`/var/lib/pkg/<name>.files`: the pack owns them.

```json
{
  "format": 1, "name": "foo", "version": "1.2.0", "type": "library",
  "title": "libfoo", "description": "The foo library.", "company": "",
  "files": [ { "path": "lib/libfoo.so.1.2.0", "mode": "0644", "uid": 0, "gid": 0 } ],
  "permissions": [], "needs": []
}
```

- **Nothing is replaced.** Install refuses (exit 8) if a file it would
  write is already there and the pack does not own it: a system library,
  or another pack's. Installing the same pack again (a newer version)
  replaces its own files.
- **`needs` are kept.** An app lists what it needs:
  `"needs": [{ "lib": "libfoo.so.1", "min": "1.2" }]`. `pkg install`
  refuses it (exit 7) while `/lib/libfoo.so.1` is missing, saying which
  to install first, or while the installed release is older than `min`.
  The release is read from the file name the library has in `/lib`
  (`libfoo.so.1.2.0` is 1.2.0), so name a library file by its full
  release; one without (`lua/vec.so`) meets no `min`. `applaunch` and
  the daemon manager check the same before they start an app, in case
  a library went missing since.
- **Remove waits.** `pkg remove foo` refuses (exit 7) while an installed
  pack needs one of foo's files, and names the packs; otherwise it deletes
  the files, the links and the list.
- **Lua modules** ride on it: a library pack with `lib/lua/vec.so` (a C
  module, `lua_api.md`, "C modules") or `lib/lua/vec.lua` puts it where
  every Lua app's `require` looks. A Lua app names it in `lua.modules`
  (checked by `/bin/lua` at start) and in `needs` (`"lua/vec.so"`,
  checked by `pkg`).

A native app links against the library as against any of the system's
(by its soname: `leptos-cc -o app main.c libfoo.so.1.2.0` records
`libfoo.so.1`), and `mkpack` accepts a library its `needs` name.

## Lua apps

A lua-app's pack holds only its script and data; it must not bundle
`bin/lua` (`mkpack` refuses). Before the script runs, `/bin/lua --pack`
compares the manifest's `lua` block with the system:

- `lua.version` must match the system Lua's leading parts: `"5.5"` matches 5.5.x.
- A LeptOS module (`term`, `gfx`, `zip`, `sys`, `audio`, `mgf`, `game`,
  `app`, `test`, `daemon`) must have the same
  major version and an equal or newer minor one: an app asking for gfx
  `"1.1"` runs with gfx 1.3. Standard libraries (`string`, `table`, ...)
  are checked against the Lua version.
- Anything missing or different is listed in a Continue/Abort dialog.

Ask for the oldest version that has everything you use; `lua_api.md`
says which version added what.

### Laying out a bigger app

An app of more than one file keeps its modules in the pack and loads
them with `require`. `/bin/lua --pack` puts the pack's module folders
before the system's on `package.path`: by default `src/` and the pack's
top, so

    main.lua            entry.script: "main.lua"
    src/view.lua        require "view"
    src/ui/menu.lua     require "ui.menu"
    src/ui/init.lua     require "ui"
    assets/logo.png     data: app.asset("assets/logo.png") (lua_api.md, "app")
    tests/view_test.lua unit tests: lua --test /apps/<name> (lua_api.md, "test")
    lib/lua/fast.so     a C module: require "fast" (lua_api.md, "C modules")
    locale/...          translations (localization.md)

`"lua": { "path": ["src", "vendor"] }` replaces the default list; each
folder must be in the pack (`mkpack` checks, and refuses `..` and
absolute paths). The path is set only for the pack's own Lua, not passed
to programs it starts. A script run by hand without `--pack` gets only
the system's path. The Image Viewer is laid out this way
(`src/packs/imageview`), and so is the devkit's `lua-app` template.

`mkpack` compiles every `.lua` file of a Lua pack: one that does not
compile stops the pack, with its file and line. It then looks for each
`require "name"` written in them: a module of `/bin/lua`'s own, one of
`lua.modules`, or a file on the pack's Lua path. One it finds nowhere is
a warning (a library in `/lib/lua` may give it on LeptOS); with
`mkpack --strict` it is an error. Comments are skipped; a `require` of a
name worked out at run time is not looked at.

## Limits

- A manifest is at most 128 KiB. `applaunch` reads only its first 4 KiB,
  and it and `pkg` look for a key by its quoted name anywhere in the text:
  put `name`, `version`, `type` and `entry` near the top, and do not use
  those names as keys elsewhere in it.
- A pack holds at most 1024 entries, counting the manifest, `SHA256SUMS` and
  its signature (256 before LeptOS 2027.1). For more files than a command
  holds, give `mkpack` a list: `@files.txt`, with one `path=file` on a line.
- Paths in a pack are relative, use `/`, contain no `..` and are at most 95
  characters long.
- A file name is at most 123 characters (RatFS).

## Building and installing

`mkpack` checks that the manifest is valid JSON and has a `type`, for a
lua-app or lua-daemon the `entry.script` and `lua` block, for a
native-daemon the `entry.exec`, for a library pack its `lib/` files, and
that `needs` is a list of libraries. It signs the pack when
`PACK_KEY` names a minisign key (`pack_keys.md`). On LeptOS, as root:

    pkg install myapp.lapp        # checks, copies to /var/lib/pkg, mounts at /apps/myapp
    applaunch myapp
    pkg remove myapp

The App Manager installs packs too (its Install button).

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
| `type` | yes | `"native-app"` (a program in the pack) or `"lua-app"` (a script for `/bin/lua`). `applaunch` refuses any other type. |
| `entry.exec` | native-app | The program to run, as a path in the pack (`bin/myapp`). |
| `entry.script` | lua-app | The script to run, as a path in the pack (`share/myapp/main.lua`). `mkpack` checks that it is in the pack. |
| `entry.args` | no | Arguments, always passed. At most 16, each up to 159 characters. |
| `entry.default_args` | no | Arguments used only when the app is started with none, such as a sample document that a file the user opens replaces. |
| `entry.pick_var`, `entry.pick_paths` | no | `${<pick_var>}` in an argument becomes the first of `pick_paths` that exists. Doom uses it to prefer the user's WAD over the bundled one. |
| `terminal` | no | `true`: a text-mode app, run in a new Terminal window. |
| `game` | no | `true`: a game. The Games app lists it, and `applaunch` records each time it is played, how long (`games.md`). |
| `achievements` | no | a game's achievements: the path in the pack of a JSON file that declares them (`porting-games.md`). libgame reads it; the Games app shows them |
| `lua.version` | lua-app | The Lua it was written for: `"5.5"`. |
| `lua.modules` | lua-app | Each module it `require`s, with the version it needs: `{ "gfx": "1.1", "sys": "1.0" }`. See "Lua apps" below. |
| `file_types` | no | Extensions the app opens, with their dot (`[".epub"]`). `open` offers the app for those files (`file_types.md`). |
| `file_arg` | no | `"url"`: hand the file over as a `file://` URL (`file_types.md`). |
| `files` | yes | Every file in the pack, with its `mode` (`"0755"` for a program, `"0644"` otherwise). Write bits are dropped: a pack is read-only. `uid` and `gid` are written as `0` and not used. |
| `permissions`, `needs` | yes | Written as `[]`. Reserved for later; nothing reads them yet. |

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
| either, with `"terminal": true` | `/bin/terminal -T <title> <the command above>` |

The app runs as the user who started it. Its working directory is
whatever its starter's was (the desktop's, from a launcher), so open your
own files through `${pack}` passed in `args` (in C, from `argv`; in Lua,
from `arg`), not by relative paths.

Its environment has `LEPT_APP` (the pack's name) and `LEPT_APP_DIR`
(where the pack is mounted, `/apps/<name>`), for libraries that need to
know which app they serve (libgame).

## Lua apps

A lua-app's pack holds only its script and data; it must not bundle
`bin/lua` (`mkpack` refuses). Before the script runs, `/bin/lua --pack`
compares the manifest's `lua` block with the system:

- `lua.version` must match the system Lua's leading parts: `"5.5"` matches 5.5.x.
- A LeptOS module (`term`, `gfx`, `zip`, `sys`, `audio`) must have the same
  major version and an equal or newer minor one: an app asking for gfx
  `"1.1"` runs with gfx 1.3. Standard libraries (`string`, `table`, ...)
  are checked against the Lua version.
- Anything missing or different is listed in a Continue/Abort dialog.

Ask for the oldest version that has everything you use; `lua_api.md`
says which version added what.

## Limits

- `pkg` and `applaunch` read only the first 4 KiB of the manifest, and look
  for a key by its quoted name anywhere in the text. Keep the file short,
  put `name`, `version`, `type` and `entry` near the top, and do not use
  those names as keys elsewhere in it.
- A pack holds at most 256 entries, counting the manifest, `SHA256SUMS` and
  its signature.
- Paths in a pack are relative, use `/`, and contain no `..`.
- A file name is at most 123 characters (RatFS).

## Building and installing

`mkpack` checks that the manifest is valid JSON and has a `type`, and for a
lua-app the `entry.script` and `lua` block. It signs the pack when
`PACK_KEY` names a minisign key (`pack_keys.md`). On LeptOS, as root:

    pkg install myapp.lapp        # checks, copies to /var/lib/pkg, mounts at /apps/myapp
    applaunch myapp
    pkg remove myapp

The App Manager installs packs too (its Install button).

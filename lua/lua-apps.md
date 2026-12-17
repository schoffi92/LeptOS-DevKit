# Lua apps

A Lua app is a script that runs on LeptOS's own `/bin/lua` (Lua 5.5). Its
pack holds only the script and its data; there is nothing to compile.

## The pack

The template's `make lapp` packs every `.lua` file of the folder under
`share/<name>/`:

    mkpack <name>.lapp manifest.json share/<name>/main.lua=main.lua

The manifest says which script to run and what it needs:

```json
"type": "lua-app",
"entry": { "script": "share/myapp/main.lua", "args": [] },
"lua": { "version": "5.5", "modules": { "gfx": "1.0" } },
```

List in `"modules"` every LeptOS module the script `require`s (`gfx`,
`term`, `zip`, `sys`, `audio`), each with the oldest version that has
what you use (`lua_api.md` says which version added what). Before your
script runs, `/bin/lua` compares that with the system and warns the user
if it does not match. A terminal app adds `"terminal": true`.

## Writing it

- `require "gfx"` and the others: no module is a global.
- The working directory is not the pack. Reach your own files through
  the script's path: `local dir = arg[0]:match("^(.*/)")`, then
  `dir .. "logo.png"`. To split the app into files:
  `package.path = dir .. "?.lua;" .. package.path`.
- An app started from the desktop has no environment: use `sys.home()`,
  not `os.getenv("HOME")`. Keep settings in
  `sys.home() .. "/.config/<name>/"` (make it with `sys.mkdir`).
- Errors: a Lua error stops the script. Functions that can fail in normal
  use (opening a file, a cancelled dialog) return `nil, message` instead.
- Modules in C cannot be loaded; Lua files can.

## Trying it without a pack

On LeptOS, a script runs straight away: `lua main.lua`. Copy it there
with `wget` (`docs/getting-started.md`), or write it in LeptOS's editor
(`edit main.lua`).

## Examples on LeptOS

The system's own Lua apps are readable on the running system:
`/apps/calc/share/calc/calc.lua` (a calculator: a window, buttons, keys),
`/apps/edit/share/edit/edit.lua` (a terminal editor), and the EPUB reader
and Lepton GP (fonts, images, zip, sound, a game loop) in `/apps/epubreader`
and `/apps/leptgp`.

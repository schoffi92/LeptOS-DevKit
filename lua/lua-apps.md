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

## Translations

The text can follow the user's language (Appearance), as LeptOS's own
apps do. Keep it English in the script, and look it up where it is
shown (`sys` 1.2, `lua_api.md`):

    local _, ngettext = sys.gettext("myapp")      -- the pack's name
    w:text(20, 20, _("Click me"), 0xFFFFFF, 2)
    local s = ngettext("%d file", "%d files", n):format(n)

Do not name a throwaway variable `_` (`for _, v in ipairs(t)`): it would
hide the lookup. The lua-window template does this. On the build machine
(GNU gettext's tools):

    make pot                                     # locale/myapp.pot: every marked string
    msginit -l de -i locale/myapp.pot -o locale/de.po
    # translate de.po (a text file; Poedit and other .po editors work too)
    make lapp                                    # compiles locale/*.po into the pack

Text without a translation shows in English.

## Trying it without a pack

On this PC, `make run` makes the pack and runs it in the LeptOS
simulator (`docs/simulator.md`). It is the pack, as LeptOS gets it, with
its translations.

On LeptOS, a script runs straight away: `lua main.lua`. Copy it there
with `wget` (`docs/getting-started.md`), or write it in LeptOS's editor
(`edit main.lua`).

## Examples on LeptOS

The system's own Lua apps are readable on the running system:
`/apps/calc/share/calc/calc.lua` (a calculator: a window, buttons, keys),
`/apps/edit/share/edit/edit.lua` (a terminal editor), and the EPUB reader
and LeptOS GP (fonts, images, zip, sound, a game loop) in `/apps/epubreader`
and `/apps/leptgp`.

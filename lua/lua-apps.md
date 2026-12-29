# Lua apps

A Lua app is a script that runs on LeptOS's own `/bin/lua` (Lua 5.5). Its
pack holds only the script and its data; there is nothing to compile.

Start from a template: `lapp-new lua-window counter` (one script, a
window), or `lapp-new lua-app notes` for an app in parts with tests:

    main.lua              the window, on require "app"'s loop
    src/tally.lua         what the app knows: require "tally"
    tests/tally_test.lua  its unit tests: make test

`make test` runs `tests/*.lua` in the LeptOS simulator on this PC
(`lua --test`, `lua_api.md`, "test"); on LeptOS, `lua --test /apps/notes`
runs them in the installed pack. `make lapp` compiles every script on the
way, so a syntax error stops it with the file and line, and warns of a
`require` it cannot find.

## The pack

The lua-window template's `make lapp` packs every `.lua` file of the
folder under `share/<name>/` (lua-app's keeps the folder's layout:
`main.lua`, `src/...`, `tests/...`):

    mkpack <name>.lapp manifest.json share/<name>/main.lua=main.lua

The manifest says which script to run and what it needs:

```json
"type": "lua-app",
"entry": { "script": "share/myapp/main.lua", "args": [] },
"lua": { "version": "5.5", "modules": { "gfx": "1.0" } },
```

List in `"modules"` every LeptOS module the script `require`s (`gfx`,
`term`, `zip`, `sys`, `audio`, `mgf`, `game`, `app`, `test`, and a C
module of your own or one in `/lib/lua`), each with the oldest version
that has what you use (`lua_api.md` says which version added what). Before your
script runs, `/bin/lua` compares that with the system and warns the user
if it does not match. A terminal app adds `"terminal": true`.

## Writing it

- `require "gfx"` and the others: no module is a global.
- The working directory is not the pack. Reach your own files through
  the script's path: `local dir = arg[0]:match("^(.*/)")`, then
  `dir .. "logo.png"`. To split the app into files, put the modules in
  the pack's `src/` folder: `require "view"` finds `src/view.lua` (or
  list other folders as `"lua": { "path": [...] }` in the manifest).
- An app started from the desktop has no environment: use `sys.home()`,
  not `os.getenv("HOME")`. `require "app"` does the common parts: the
  pack's files (`app.asset`), settings saved and loaded
  (`app.load_config`, `app.save_config`), a data folder, translations,
  timers and a window loop (`lua_api.md`, "app").
- On LeptOS, `lua -m` lists the modules there are, and `lua -m gfx`
  shows what one offers (`lua_api.md`, "What a module offers"). Give a
  module of your own a `_VERSION`, and a `_DOC` table if others use it.
- Errors: a Lua error stops the script. Functions that can fail in normal
  use (opening a file, a cancelled dialog) return `nil, message` instead.
- Modules can be written in C: `lapp-new lua-cmodule vec` starts an app
  with one (`csrc/fast.c`, built by `leptos-cc -shared` into
  `lib/lua/fast.so`; `lua_api.md`, "C modules"). `make run` and `make test`
  build it for this PC too, for the simulator (`docs/simulator.md`,
  "Modules in C").
- A module several apps share goes in a library pack (`"type":
  "library"`, its file in `lib/lua/`): `pkg install` puts it in
  `/lib/lua`, where every app's `require` finds it. An app that uses it
  lists it in `lua.modules` and in `"needs": ["lua/vec.so"]`, so `pkg`
  installs the app only once the library pack is there (`manifest.md`,
  "Library packs").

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

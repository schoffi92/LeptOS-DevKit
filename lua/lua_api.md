# Lua on LeptOS: the modules

`/bin/lua` is Lua 5.5 with all of its standard libraries, plus ten
modules of LeptOS's own. Of the standard ones, `io.popen` and `os.execute`
run a command line with `/bin/sh -c` (`docs/shell.md`): `io.popen(cmd)`
reads its output, `io.popen(cmd, "w")` writes its input, and closing the
file, like `os.execute(cmd)`, gives `true, "exit", 0`, or `nil, "exit", n`
for a command that failed. Quote file names you put in a command line:
`"'" .. name:gsub("'", "'\\''") .. "'"`. Modules can also be written in C
("C modules", below).

| Module | Version | For |
|---|---|---|
| `term` | 1.1 | full-screen terminal programs: raw keys (with their modifiers), the terminal's size |
| `gfx` | 1.91 | windows, drawing, mouse and keyboard, game pads, fonts, images, screenshots, system dialogs, notifications |
| `zip` | 1.0 | reading zip archives (and `.epub` files) |
| `sys` | 1.8 | directories, the home directory, the user's language and translations, the clipboard, the modules there are, saving a file safely |
| `audio` | 1.4 | playing sound; decoding sound files; a level meter and spectrum; internet radio; an equalizer |
| `mgf` | 1.0 | widgets (MGF, LeptOS's toolkit): buttons, fields, lists, trees, menus, dialogs, Qt Designer forms |
| `game` | 1.0 | for games: achievements, stats, saves, time played (libgame) |
| `app` | 1.0 | what every app needs: its name and files, data and settings folders, saved settings, translations, timers, an optional window loop |
| `test` | 1.0 | unit tests for a pack's modules, run by `lua --test` |
| `daemon` | 1.0 | a daemon run by the daemon manager: on_start/stop/pause/resume, timers, its log (not in the simulator) |

A module is loaded with `require`; none is a global:

```lua
local gfx = require "gfx"
local ok, audio = pcall(require, "audio")      -- optional: carry on without it
```

`require` also finds Lua files: in `/lib/lua`, then in the working
directory (`?.lua`, `?/init.lua`). A pack's script, run with
`lua --pack` (as `applaunch` and the daemon manager do), finds the
pack's own modules first: in its `src/` folder and at its top, or in the
folders its manifest lists as `"lua": { "path": ["src", "vendor"] }`
(`manifest.md`, "Lua apps"):

```lua
local view = require "view"     -- src/view.lua in the pack
local util = require "ui.util"  -- src/ui/util.lua
```

The ten above are compiled into `/bin/lua`. Modules written in C load
from `.so` files: a pack's `lib/lua/`, then `/lib/lua/` ("C modules").

Run a script with `lua script.lua args`, a line with `lua -e "..."`, or
start the interactive prompt with `lua`. `lua --test <pack>` runs a
pack's unit tests ("test", below).

### What a module offers

Every module has a `_VERSION`, the version this document gives it (Lua's
own: Lua's). `lua -m` lists the modules `require` can load
(`sys.modules()`); `lua -m <name>` loads one and shows its version and
fields, and the `_DOC` lines it has; given a pack's folder, its own
modules count too:

    $ lua -m app
    app 1.0
    require "app": an app's name and files, its settings, timers, a window loop
      after(ms, fn): fn once, after ms; an id
      asset(path): a file in the pack, app.dir .. "/" .. path
      ...
    $ lua -m cmod /apps/tests/share/luapack
    $ lua -m --load          the list, every module loaded for its version

A module of your own can say what it offers with `_DOC`, a table: its
first item a line about the module, then a line for each field by name
(`_DOC.add = "add(a, b): their sum"`). Fields whose names start with `_`
are not shown. This document stays the reference for LeptOS's modules. An app made for others ships as
a `lua-app` pack (`manifest.md`).

## Versions

Each module carries its version as `_VERSION` (`gfx._VERSION` is
`"1.91"`). The minor number goes up when the module only grows: an app
written for gfx 1.1 runs on 1.91. The major number goes up when something
changes or goes away. A lua-app's manifest names the version it needs of
each module (`"lua": { "modules": { "gfx": "1.1" } }`); `/bin/lua` warns
before running an app that asks for more than the system has.

What each version added:

- gfx 1.1: `gfx.form`. gfx 1.2: `w:wait(ms)`, `gfx.clock`, `w:trapezoid`,
  `w:ellipse`, `w:clip`. gfx 1.3: resizable windows and the `resize` event.
  gfx 1.4: `gfx.screen`, `gfx.modes`, `gfx.setmode` and the `screen` event.
  gfx 1.5: `gfx.wait`, for programs with several windows, and `gfx.open`'s
  `x`, `y`; `gfx.theme`,
  `w:uifont` and the `look` event, to draw in the user's look. gfx 1.6:
  the mouse wheel (`kind = "wheel"`) and middle button; image methods
  `size`, `pixel`, `rotate`, `flip`, `scale`; `gfx.loadimage`'s pixel limit.
  gfx 1.7: `gfx.screenshot` and `img:savepng`. gfx 1.8: game pads
  (`gfx.pads`, `gfx.pad`, `gfx.rumble`). gfx 1.9: `gfx.notify`.
  gfx 1.91: `gfx.clipimage` and `img:copy` (not 1.10, which is less than
  1.9 to a script that compares it as a number).
- audio 1.1: `audio.load` (sound files) and `audio.levels`. audio 1.2:
  `audio.radio` and `audio.resolve` (internet radio). audio 1.3:
  `audio.eq` (a 10-band equalizer). audio 1.4: `audio.clipboard` and
  `audio.setclipboard`.
- sys 1.1: `sys.lang`. sys 1.2: `sys.gettext`. sys 1.3: `sys.dir`. sys 1.4:
  `sys.clipboard`, `sys.setclipboard`. sys 1.5: `sys.modules`. sys 1.6: 4096 bytes of text on the
  clipboard (255 before). sys 1.7: `time` in `sys.dir`'s entries.
  sys 1.8: `sys.savefile`.
- term 1.1: `term.keys`: keys with Shift, Ctrl and Alt, the F-keys.

Errors that can happen in normal use (a file that is not there, a
cancelled dialog) come back as `nil, message`, as `io.open` does. Wrong
arguments raise a Lua error.

## term

For programs that run in a Terminal window and read every key (an editor,
a game). Use `"terminal": true` in the pack's manifest.

| Function | Returns |
|---|---|
| `term.raw()` | `true`, or `nil, err`. Raw mode: no echo, no line editing, each key as it is pressed. Output keeps `"\n"` → `"\r\n"`. The terminal is put back when Lua exits, even after an error. |
| `term.restore()` | `true`, or `nil, err`. Back to line mode. |
| `term.readkey()` | `name, bytes`; `nil` at the end of input. |
| `term.size()` | `cols, rows` |
| `term.isatty()` | whether standard input is a terminal |
| `term.keys(on)` | `true`. Asks the terminal for keys with their modifiers and the F-keys (1.1); `term.restore()` and the end of the program switch it off again. Without it a program gets the plain names only, as the shell and `less` do. |

Key names: a character is itself (`"a"`, `"A"`, `" "`, or a UTF-8 one
such as `"ő"`); the others are `"enter"`, `"tab"`, `"backspace"`,
`"escape"`, `"up"`, `"down"`, `"left"`, `"right"`, `"home"`, `"end"`,
`"insert"`, `"delete"`, `"pageup"`, `"pagedown"`, `"ctrl-a"` ...
`"ctrl-z"`; anything else is `"unknown"`. The second result is always
the raw bytes. After `term.keys(true)` also `"f1"` ... `"f12"`,
`"shift-tab"`, and the keys above with what was held in front, in the
order `ctrl-`, `alt-`, `shift-`: `"shift-up"`, `"ctrl-right"`,
`"ctrl-shift-end"`, `"shift-f3"`. (The Terminal sends them as xterm does,
`ESC [ 1 ; 2 A` for Shift+Up, once a program writes `ESC [ ? 2027 h`.)
Ctrl with a letter stays `"ctrl-a"` ... (Ctrl+H is `"backspace"`, Ctrl+I
`"tab"`, Ctrl+M `"enter"`: the same bytes).

Do not mix `term.readkey` with `io.read`: each keeps its own buffer, and
one would miss keys the other took.

```lua
local term = require "term"
term.raw()
io.write("\27[2J\27[Hpress q to quit\n")
while true do
  local k = term.readkey()
  if not k or k == "q" then break end
  io.write("key: ", k, "\n")
end
term.restore()
```

## gfx

### Windows

```lua
local gfx = require "gfx"
local w = assert(gfx.open(320, 200, "Hello"))
w:fill(0, 0, 320, 200, 0x202830)
w:text(16, 16, "Hello, LeptOS", 0xFFFFFF, 2)
w:show()
w:focus()
while true do
  local e = w:wait()
  if e.type == "close" then break end
  if e.type == "key" and e.pressed and e.char == "q" then break end
end
w:close()
```

Nothing calls the app back: the app draws, calls `w:show()`, and loops on
`w:wait()`. After a change, draw again and `show` again. Drawing goes to
the window's own pixels; `show` sends what changed to the screen.

| Function | Returns |
|---|---|
| `gfx.open(width, height [, title] [, opts])` | a window, or `nil, err`. `opts`: `{ resizable = true }` lets the user maximise it (1.3); `{ x =, y = }` asks for a place on the screen, the inside's top-left corner, below its title bar (1.5). Without them the display chooses. |
| `gfx.clock()` | milliseconds since boot, a float (1.2) |
| `gfx.screen()` | `width, height` of the usable screen, below the top strip (1.4) |
| `gfx.modes()` | the screen modes the display can switch to, `{ {width=, height=}, ... }` smallest first, then the mode it is in as `width, height`. A display with no driver for its card has one mode (1.4) |
| `gfx.setmode(width, height)` | switch the screen mode: `true`, or `nil, message`. Only the logged-in user may; every window then gets a `screen` event. Users choose theirs in the Display settings, so most apps never call this (1.4) |
| `gfx.screenshot(["screen" or "window"])` | what is on the screen as an image, `image, width, height`; `"window"`: the active window with its frame. `nil, message` if refused: only the logged-in user (or root) may, and not while the password prompt is up. The pointer is not in it (1.7). See `screenshots.md` |

Methods of a window. Those that draw return the window, so calls chain:
`w:fill(...):text(...):show()`.

| Method | |
|---|---|
| `w:fill(x, y, width, height, color)` | a filled rectangle |
| `w:text(x, y, s, color [, scale])` | UTF-8 text, top-left at `x, y`; `scale` (default 1) magnifies the built-in font |
| `w:textwidth(s [, scale])` | the width `text` would draw, in pixels |
| `w:setfont(font)` | draw text with a font from `gfx.loadfont`; `nil` for the built-in font |
| `w:uifont()` | draw text in the font the user chose in Appearance (none chosen: the built-in one). Returns `scale, line_height`: give `scale` to `w:text` and `w:textwidth` (2 for the built-in font, 1 for a chosen one); a line of text is `line_height` pixels (1.5) |
| `w:blit(image, x, y [, width, height])` | draw an image from `gfx.loadimage`, scaled to the rectangle (default: its own size), blending its alpha. The scaling takes the nearest pixel: fast, and right for enlarging; to show a picture smaller, draw an `img:scale` copy |
| `w:trapezoid(x1, y1, hw1, x2, y2, hw2, color)` | a shape with horizontal top and bottom edges: row `y1` is centred on `x1`, `hw1` pixels each side, row `y2` on `x2`, `hw2`, rows between interpolated (1.2) |
| `w:ellipse(cx, cy, rx, ry, color)` | a filled ellipse (1.2) |
| `w:clip(x, y, width, height)`, `w:clip()` | `fill`, `trapezoid` and `ellipse` draw only inside the rectangle, until lifted with `w:clip()` (1.2) |
| `w:show()` | put what was drawn on the screen |
| `w:size()` | `width, height` (they change when a resizable window is maximised) |
| `w:focus()` | ask for the keyboard focus. A new window has none until it is clicked. |
| `w:wait([ms])` | the next event, as a table; with `ms`, at most that long, then `{ type = "timeout" }` (1.2). Events for the program's other windows come back as `other`, so a program with several windows uses `gfx.wait` |
| `gfx.wait([ms])` | the next event of any of the program's open windows, with `e.window` the window it is for; with `ms`, at most that long (a `timeout` has no `window`). An error if no window is open (1.5) |
| `w:close()` | close it. A window is also closed when it is garbage-collected. |

Colours are integers `0xRRGGBB`.

### Events

`w:wait()` returns a table with a `type`:

| Event | Fields |
|---|---|
| `key` | `scancode` (PC set 1: Esc `0x01`, Backspace `0x0e`, Enter `0x1c`; arrows come with `extended`), `char` (the UTF-8 character typed, in the user's keyboard layout, or `nil`), `pressed` (false on release), `shift`, `ctrl`, `alt`, `extended` |
| `mouse` | `x`, `y` (in the window), `kind` = `"move"`, `"press"`, `"release"` or `"wheel"`, `left`, `right`, `middle` (buttons held), `time` (when it was made, as `gfx.clock()`; for double clicks). A `wheel` event has `wheel`: the notches turned, positive towards the user (scroll down, zoom out), negative away; it goes to the window under the pointer, focused or not (1.6) |
| `close` | the close box was clicked |
| `focus` | `focused`: the window got or lost the keyboard focus |
| `resize` | `width`, `height`: a resizable window was maximised or restored. The clip box is reset; draw everything again at the new size (1.3) |
| `screen` | `width`, `height`: the screen mode changed; the new usable screen size. A window that should fill the screen opens again at the new size (1.4) |
| `timeout` | `w:wait(ms)` or `gfx.wait(ms)` ran out of time |
| `look` | `theme`: the user chose another theme (its codename). Take its colours with `gfx.theme(e.theme)` and draw again (1.5) |
| `other` | anything else: ignore it |

For a game, wait for at most the time left in the frame:

```lua
local next_frame = gfx.clock()
while running do
  local e = w:wait(math.max(1, math.floor(next_frame - gfx.clock())))
  if e.type == "close" then break end
  if gfx.clock() >= next_frame then
    update(); draw(); w:show()
    next_frame = next_frame + 1000 / 30
  end
end
```

With two windows, one loop serves both:

```lua
local player = assert(gfx.open(300, 120, "Player"))
local list = assert(gfx.open(300, 400, "Playlist"))
while true do
  local e = gfx.wait(40)                -- 25 times a second at least
  if e.type == "close" and e.window == player then break end
  if e.type == "close" and e.window == list then list:close() end
  if e.window == list then on_list(e) elseif e.window == player then on_player(e) end
  update()                              -- keep the sound going, redraw
end
```

### The user's look (1.5)

An app that draws its own controls can take the colours of the theme the
user chose, so it looks like the system's own windows:

| Function | Returns |
|---|---|
| `gfx.theme([codename])` | the theme's colours, by their keys in the theme file (`docs/theme_format.md`): `window`, `text`, `text_dim`, `field`, `button`, `button_text`, `default_button`, `default_button_text`, `accent`, `outline`, `scroll_track`, `scroll_thumb`, `selection`, `selection_text`, `error`, ... Also `name` (the codename), `line` (a control's border, pixels) and `uppercase` (button labels in capitals). Without a codename: the user's theme; one that cannot be read gives the built-in Light |

```lua
local th = gfx.theme()
local scale, lh = w:uifont()
w:fill(0, 0, 300, 100, th.window)
w:text(8, 8, "Hello", th.text, scale)
-- in the loop: if e.type == "look" then th = gfx.theme(e.theme) ... draw again
```

### Fonts and images

| Function | Returns |
|---|---|
| `gfx.loadfont(path, px [, mono_w])` | `font, height, ascent`, or `nil, err`. A TrueType file drawn at `px` pixels; `mono_w > 0` puts every character in a cell that wide. `height` is the line height, `ascent` the baseline from the top. |
| `gfx.loadimage(bytes [, maxpixels])` | `image, width, height, format`, or `nil, err`. Decodes PNG, JPEG, GIF, BMP, TGA, PNM or WebP from a string (read a file with `io.open(path, "rb"):read("a")`, or an archive entry with `zip`). Images over `maxpixels` are refused: 8 million unless given, at most 50 million (1.6). Each pixel takes 4 bytes of memory. |

Methods of an image (1.6):

| Method | |
|---|---|
| `img:size()` | `width, height` |
| `img:pixel(x, y)` | `r, g, b, a` (0..255), or nothing outside the image |
| `img:rotate(quarters)` | turn it clockwise by that many quarter turns (negative: anticlockwise), in place; returns the image |
| `img:flip("h" or "v")` | mirror it left-right or top-bottom, in place; returns the image |
| `img:scale(width, height)` | a new image of that size, smoothly scaled: each pixel the average of what it covers when smaller, bilinear when larger, weighted by alpha so transparent pixels do not bleed. The original stays |
| `img:savepng(path)` | write it as a PNG file: `true`, or `nil, message` (1.7) |
| `img:copy()` | put it on the clipboard: `true`, or `nil, message` (over 32 MB, no clipboard) (1.91) |
| `gfx.clipimage()` | `image, width, height`: the picture on the clipboard, or `nil` when it holds none (1.91) |

The system fonts are in `/usr/share/font`.

### System dialogs

Each blocks until the user closes it. Cancel gives `nil`; a dialog that
could not start gives `nil, message`.

| Function | Returns |
|---|---|
| `gfx.openfile([filter [, startdir]])` | a path. `filter`: `".png,.jpg"` or `"*"`. |
| `gfx.savefile([filter [, startdir]])` | a path. `startdir` may end in a file name, which is offered. |
| `gfx.pickfolder([startdir])` | a path |
| `gfx.input(prompt [, initial])` | the text typed |
| `gfx.message(text [, level [, buttons]])` | `true` for OK/Yes/Continue, `false` otherwise. `level`: `"info"`, `"warning"`, `"error"`; `buttons`: `"ok"`, `"okcancel"`, `"yesno"`, `"continueabort"`. `"\n"` starts a new line. |
| `gfx.info(text)`, `gfx.warning(text)`, `gfx.error(text)` | a message with an OK button |
| `gfx.confirm(text)` | `true` for Yes, `false` for No |
| `gfx.pickcolor([initial])` | `0xRRGGBB` |
| `gfx.pickfont([baked [, filter]])` | a font's path: the `.ttf`, or with `baked` a bitmap font made from it. `filter` `".ttf"` offers only TrueType fonts. |
| `gfx.pickfontstyle([style])` | a style: `{ family = path or "", size = px, bold = b, italic = b, color = c or nil }`; `style.filter` limits the fonts offered |
| `gfx.properties(path)` | the file-properties window for an absolute path |
| `gfx.notify(title [, body [, icon [, app [, ms]]]])` | a notification: a toast in the screen's corner for `ms` (default 5000), from the session's notification service (1.9). `icon` is an image's path. `true`, or `nil` and why (`"no notification service"`) |
| `gfx.form(ui [, valuesfile])` | `{ name = "value", ... }`: a dialog laid out in Qt Designer (1.1). `ui` is a `.ui` file's path or its XML; `valuesfile` a `key=value` file that fills the form and gets the new values on OK. All values are strings: a checkbox `"1"` or `"0"`, a colour `"rrggbb"`. The supported `.ui` subset is in `form_dialog.md`. |

### Game pads (1.8)

Pads are asked, not sent as events: a game reads its pad once a frame.
Only the user at the screen (and root) may read them; for anyone else
`gfx.pads()` is empty. See `gamepads.md` for the pads LeptOS reads and
their settings.

| Function | Returns |
|---|---|
| `gfx.pads()` | a list of `{ id, name, type, standard, rumble, buttons, axes, vendor, product }`. `type`: `"xboxone"`, `"xbox360"`, `"ps4"`, `"ps5"`, `"mapped"`, `"hid"`; `standard`: it is in the standard layout |
| `gfx.pad(id)` | its state, or `nil` when it is gone. A standard pad: `a b x y lb rb back start ls rs guide misc` and `up down left right` (`true` while held), `lx ly rx ry` (the sticks, -1 to 1, down is +), `lt rt` (the triggers, 0 to 1). Any pad also has `buttons` (`[1]`, `[2]`, ... `true` while held), `axes` (-1 to 1) and `up down left right` from its hat |
| `gfx.rumble(id, strong, weak [, ms])` | `true`, or `nil, message`. The big and the small motor, 0 to 1, for `ms` (300 if not given, at most 10000); `0, 0` stops |

## zip

Reads zip archives. The whole file is read into memory, so it suits
documents, not huge archives.

| Function | Returns |
|---|---|
| `zip.open(path)` | an archive, or `nil, err` |
| `a:read(name)` | the entry's bytes, or `nil, err` |
| `a:names()` | a list of every entry's name |
| `a:exists(name)` | `true` or `false` |
| `a:close()` | closes it (also on garbage collection) |

## sys

What the standard `io` and `os` libraries cannot do on LeptOS.

| Function | Returns |
|---|---|
| `sys.dir(path)` | the directory's entries sorted by name, `{ {name =, dir = true/false, size =, time =}, ... }`, or `nil, err`; `.` and `..` are not among them (1.3); `time` is the last change, in seconds since 1970 as `os.date` takes it, or `nil` if not known (1.7) |
| `sys.clipboard()` | the text on the system clipboard, or `nil` when it holds none (it is empty, or holds files, a picture or a sound: `clipboard.md`) (1.4) |
| `sys.setclipboard(text)` | `true`, or `nil, err`: puts text on the clipboard, for Ctrl+V in any program. At most 4096 bytes (255 before 1.6), without zero bytes; longer is refused, not cut, so keep your own copy too (1.4) |
| `sys.savefile(path, text)` | `true`, or `nil, err`: writes `text` to the file the safe way (1.8). It is written beside the old file and takes its place when complete, so a full disk or a power cut leaves the old one. The file keeps its mode and owner, and a symbolic link stays a link. |
| `sys.mkdir(path)` | `true`, or `nil, err`. A directory that already exists counts as success. Parents are not made: make each level in turn. |
| `sys.home()` | the user's home directory, from `/etc/passwd`, or `nil`. Use it instead of `os.getenv("HOME")`, which not every program has in its environment (one that `init` starts has not). |
| `sys.lang()` | the user's language, such as `"hu_HU"` or `"en_US"` (1.1). See `language.md`. |
| `sys.modules([load])` | what `require` can load, sorted by name: `{ {name =, version =, kind =, path =}, ... }` (1.5). `kind` is `"built-in"` (in `/bin/lua`), `"standard"` (Lua's), `"system"` (in `/lib/lua`) or `"pack"` (the pack's own, on its Lua path or in its `lib/lua`); `path` is the file. `version` is there for the built-in and standard ones and for those loaded already; `load = true` loads the others to read their `_VERSION` (`error =` for one that fails). Only absolute folders of `package.path` and `package.cpath` are looked in, and a pack's top only for its own files. |
| `sys.gettext(domain [, dir])` | two functions, `_` and `ngettext`, that look text up in the domain's catalogs (1.2): `_(s)` is `s` in the user's language, or `s` itself when there is no translation; `ngettext(singular, plural, n)` picks the form for the number `n`. The catalogs are `dir/<lang>/LC_MESSAGES/<domain>.mo`; without `dir`, the pack's own `/apps/<domain>/locale` if it has one, else the system's `/usr/share/locale`. |

Translating an app (gettext, as C programs do): name the domain after the
pack, mark the text, and let `make pot` collect it.

```lua
local _, ngettext = sys.gettext("calc")
w:text(8, 8, _("Settings"), 0xFFFFFF)
local s = ngettext("%d lap", "%d laps", n):format(n)
```

The pack keeps the translations in `src/packs/<pack>/locale/`: a
`POTFILES` naming the script, the template `make pot` writes, and a
`<lang>.po` for each language. The pack's `pack.mk` puts the compiled
catalogs in the pack with `$(call pack_locale,<pack>)`.

Keep an app's settings in `sys.home() .. "/.config/<app>"`.

## audio

Sound through the system's playback service, mixed with other programs'.

| Function | Returns |
|---|---|
| `audio.open(rate [, channels [, name]])` | a stream, or `nil, err`. `channels` 1 or 2 (default 1); `name` shows in the volume mixer (default `"lua"`). |
| `s:write(samples)` | frames written. `samples` is a table of integers -32768..32767, or a string of 16-bit little-endian samples; channels interleaved. |
| `s:space()` | frames that fit now; write that many and `write` never waits |
| `s:drain([ms])` | `true` once everything is played (default limit 10000 ms) |
| `s:volume(v)` | the stream's volume, 0..256 (256 = as written) |
| `s:close()` | closes it (also on garbage collection) |
| `audio.tone(freq, ms [, amplitude])` | plays a sine wave and waits for it (beeps) |
| `audio.info()` | `{ device, rate, streams, played, peak, master, xruns }` |
| `audio.master(v)` | sets the master volume, 0..256 |

### Sound files (1.1)

`libaudiodec` decodes WAV, MP3, FLAC and Ogg Vorbis, told apart by their
first bytes, not by the name.

| Function | Returns |
|---|---|
| `audio.load(path)` | a decoder, or `nil, err` (a missing file, not a sound file, damaged) |
| `d:info()` | `{ format, rate, channels, frames, seconds }`. `format` is `"WAV"`, `"MP3"`, `"FLAC"`, `"Ogg FLAC"` or `"Ogg Vorbis"`. An MP3 says 0 frames and 0 seconds until `d:length()` |
| `d:read(frames)` | a string of 16-bit samples, channels interleaved: what `s:write` takes. At most 65536 frames a call; fewer at the end, then `nil` |
| `d:seek(seconds)` | `true`, or `false` if it cannot |
| `d:tell()` | where it is, in seconds |
| `d:length()` | the length in seconds. An MP3 is decoded to its end once to learn it (a moment for a long one), then the decoder goes back |
| `d:close()` | closes it (also on garbage collection) |
| `audio.clipboard()` | a decoder for the sound on the clipboard, or `nil` when it holds none (1.4) |
| `audio.setclipboard(samples, rate, channels)` | put a sound on the clipboard, from a string of 16-bit samples like `d:read`'s: `true`, or `nil, message` (over 32 MB, no clipboard) (1.4) |
| `audio.levels(samples, channels [, bands])` | `peaks, bars`, for a meter and a spectrum, from such a string. `peaks[c]` is channel c's loudest sample; `bars` are `bands` (default 16, at most 64) spectrum bars of the last 1024 frames, low to high, spaced evenly in pitch, -60..0 dB. All 0..1. Done in C (an FFT), so it costs a display loop little |

A player keeps the stream topped up without ever waiting in `write`:

```lua
local d = assert(audio.load(path))
local info = d:info()
local s = assert(audio.open(info.rate, info.channels, "myplayer"))
while true do
  local room = s:space()
  if room > 0 then
    local chunk = d:read(room)
    if not chunk then break end
    s:write(chunk)
    local peaks, bars = audio.levels(chunk, info.channels, 16)  -- draw them
  end
  -- ... gfx.wait(20) here, handle the windows
end
s:drain()
```

### Internet radio (1.2)

`audio.radio(url)` plays a station: an MP3 or Ogg Vorbis stream over http or
https (Icecast, SHOUTcast). The network and the decoding run in threads of
their own, so nothing here ever waits: a player reads what is ready
between its events, as it does from a file.

| Function | Returns |
|---|---|
| `audio.radio(url)` | a radio, already connecting, or `nil, err` |
| `r:read(frames)` | a string of 16-bit samples ready now: `""` while it buffers (about 2 s at the start, 1 s after running dry), `nil` once it is over |
| `r:state()` | `"connecting"`; `"buffering", percent`; `"playing"`; `"error", message`; `"ended"` (the server closed the stream) |
| `r:info()` | `{ format, rate, channels }` once the first sound is decoded, else `nil` |
| `r:title()` | the song now playing, as the station says it (ICY `StreamTitle`), or `nil` |
| `r:station()` | `{ name, genre, bitrate, type }`, from the answer's `icy-name`, `icy-genre`, `icy-br` and `Content-Type` (those the station sent) |
| `r:close()` | stops it (also on garbage collection) |
| `audio.resolve(url)` | `{ url, ... }` or `nil, err`. A playlist link (`.m3u`, `.pls`) gives the streams it names; a stream gives its own URL (after redirects). It waits for the answer, at most 10 s: use it when a station is added, not in a playing loop |

A station sending AAC or Opus is refused ("format not supported"). A
connection that drops after sound came is tried again up to three times,
with a longer wait each time; once it has played well again, the next drop
has all three. `r:close()` never waits for the network.
A radio cannot pause or seek: close it, and open it again to go on live.

### Equalizer (1.3)

`audio.eq(rate, channels)` makes a 10-band graphic equalizer for the
16-bit sound `d:read` and `r:read` give and `s:write` takes. The bands
are at 31, 62, 125, 250 and 500 Hz, 1, 2, 4, 8 and 16 kHz: the lowest a
low shelf (everything below it), the highest a high shelf, the others
peaks an octave wide. Each is a biquad filter (Robert Bristow-Johnson's
"Audio EQ Cookbook"), worked in double precision; the results are held
to 16 bits, so a boost too loud clips instead of wrapping round.

| Function | Returns |
|---|---|
| `audio.eq(rate, channels)` | an equalizer, all at 0 dB. `rate` 8000..192000, `channels` 1 or 2 |
| `e:set(gains, preamp)` | `gains`: up to 10 numbers in dB, low to high, each held to -12..12 (missing ones are 0); `preamp` in dB, -12..12, added to all of it. Takes effect from the next `process` |
| `e:process(samples)` | the samples filtered, a string of the same length. With everything at 0 dB the same string, untouched (it costs nothing) |
| `e:reset()` | forgets the past samples: after a seek or between tracks, so no click carries over |
| `e:response(freqs)` | `{ dB, ... }`: what the settings do at each frequency in `freqs`, preamp included. For drawing the curve |
| `e:bands()` | `{ 31, 62, ... 16000 }`, the bands' frequencies in Hz |

A band at or above 45% of the rate cannot be heard there and is left out
(16 kHz at 22050 Hz). Boosting adds loudness that may clip: a preamp of
minus the largest boost keeps the loudest part as it was (the Jukebox's
Auto).

```lua
local e = audio.eq(info.rate, info.channels)
e:set({ 6, 4, 2, 0, 0, 0, 0, 2, 4, 6 }, -6)       -- more bass and treble
s:write(e:process(d:read(s:space())))
```

```lua
local r = assert(audio.radio("https://example.org/stream.mp3"))
local s
while true do
  local st, extra = r:state()
  if st == "error" then print(extra) break end
  if st == "ended" then break end
  local info = r:info()
  if info and not s then s = assert(audio.open(info.rate, info.channels, "radio")) end
  local room = s and s:space() or 0
  if room > 0 then
    local c = r:read(room)
    if c and #c > 0 then s:write(c) end
  end
  -- gfx.wait(20) here: the window, r:title() for the display
end
r:close()
```

A beep:

```lua
local audio = require "audio"
local s = assert(audio.open(22050, 1, "beeper"))
local t = {}
for i = 1, 22050 do t[i] = math.floor(8000 * math.sin(2 * math.pi * 440 * i / 22050)) end
s:write(t)
s:drain()
s:close()
```

## mgf

Widgets: the Lua side of MGF, LeptOS's own toolkit (`libmgf.so`; the
guide to it, with the C side, is [mgf.md](mgf.md)). Where `gfx` draws pixels, `mgf` puts
buttons, fields, lists and menus in a window, in the user's theme, with
the keys and focus people expect.

```lua
local mgf = require "mgf"
local win = mgf.window("Hello", 320, 160)
local col = win:vbox()
local name = col:lineedit("")
name:set_placeholder("Your name")
col:button("&Greet"):on("clicked", function()
  mgf.message(win, "info", "ok", "Hello, " .. name:text())
end)
mgf.run()                       -- until the last window closes, or mgf.quit
```

**Widgets are values.** A widget is a userdata with methods
(`w:text()`); it holds fields of the program's own too (`w.count = 3`).
The same widget always comes back as the same value (`w:parent()`, a
handler's argument). When a widget is destroyed (`w:destroy()`,
`w:close()` of its window) the value stays but is dead: `w:alive()` is
false and its methods raise an error.

**Making them.** A window: `mgf.window(title, w, h [, "resizable" |
"dialog"])`, or `mgf.offscreen(w, h)` (nothing shown; for tests). Then
each widget is made by its parent's method: `vbox`, `hbox`, `grid`,
`form`, `panel`, `groupbox(title)`, `label(text)`, `button(text)`,
`checkbox(text, checked)`, `radio(text)`, `lineedit(text)`,
`textedit(text)`, `spinbox(min, max, value)`, `slider(min, max, value
[, vertical])`, `progress(max)`, `image(path)`, `separator`, `spacer`,
`listbox`, `listview`, `combobox`, `tree`, `tabs`, `scrollarea`,
`splitter([vertical])`, `menubar`, `toolbar`, `statusbar`. An `&` in a
label marks its Alt letter.

**Layout.** `set_stretch(n)`, `set_spacing(px)`, `set_margins(px)`,
`set_align("fill" | "start" | "center" | "end")`, `set_size_hint(w, h)`;
in a grid `child:place(row, col [, rows, cols])`, `grid:col_stretch(c,
n)`; in a form `form:row("&Label", field)`. These return the widget, so
they chain: `col:button("OK"):set_align("end")`.

**Every widget:** `text`, `set_text`, `name`, `set_name`, `class`,
`parent`, `window`, `find(name)`, `enabled`/`set_enabled`,
`visible`/`set_visible`, `focus`, `focused`, `checked`/`set_checked`,
`value`/`set_value` (a number, or a list's, combo box's or tab's current
one, from 1; nil for none), `set_range(min, max)`, `geometry`, `destroy`.

**Handlers:** `w:on(signal, fn)` calls `fn(w)`. Signals: `"clicked"`,
`"changed"`, `"activated"` (Enter, a double click), `"close"` (a
window's close box; `w:cancel()` keeps it open), `"resized"`,
`"focus_in"`, `"focus_out"`, `"sorted"`, `"expanding"` (a tree item
opening), `"context"` (a right click, the Menu key, Shift+F10: where, `local x, y
= w:context_pos()`; over which row, `list:row_at(x, y)`) — or Qt's names: `"toggled"`, `"valueChanged"`,
`"textChanged"`, `"returnPressed"`... `win:shortcut("Ctrl+S", fn)` works
anywhere in the window. A handler's error stops `mgf.run` and comes out
of it, with the handler's traceback.

**Lists and the rest:** `list:add(text)` (its row), `add_column(title,
width)`, `cell(row [, col])`, `set_cell(row, col, text)`, `remove(row)`,
`clear`, `count`, `sort([col, descending])`, `set_multi`,
`selected(row)`, `select(row, on)`, `row_at(x, y)`; `combo:add(text)`; `tabs:add(title)`
(the page: a column to fill); `toolbar:add(text)`; `status:message(text)`;
`area:set_widget(w)`. Trees: `tree:add_item(parent, text)` (parent nil:
at the top) gives an item; `item_text`, `set_item_text`, `children(item)`,
`item_parent`, `expand(item, open)`, `set_expandable`, `current_item`,
`set_current_item`, `event_item` (in `"expanding"`), `remove_item`.

**Menus:** `local m = mgf.menu()`; `m:add("&Save", "Ctrl+S", fn
[, { checkable = true, checked = false, enabled = true }])` calls
`fn(text, checked)`; `m:add_submenu(text, other)`, `m:add_separator()`.
Give it to a menu bar, `win:menubar():add("&File", m)`, or show it as a
context menu, `w:popup(m, x, y)`. A menu goes to one place only.

**Dialogs:** `local d = mgf.dialog(owner, title, w, h)`, fill it, add
`d:buttons(column)` (OK and Cancel), then `d:run()`: true for OK, false
for Cancel (`d:done(result)` ends it). Close it after with `d:close()`.
The system's: `mgf.message(win, "info" | "warning" | "error", "ok" |
"okcancel" | "yesno", text)` (true for OK/Yes), `mgf.input(win, prompt,
initial)`, `mgf.open_file(win, filter, dir)`, `mgf.save_file`,
`mgf.pick_folder`, `mgf.pick_color(win, 0xRRGGBB)`, `mgf.pick_font`: each
gives nil when cancelled.

**Qt Designer forms** ([form_dialog.md](form_dialog.md): the widgets a
`.ui` may hold):

```lua
local ui = assert(mgf.ui(win, "/apps/myapp/share/myapp/main.ui"))
ui:connect{
  on_save_clicked = function(w) ... end,           -- on_<objectName>_<signal>
  on_size_valueChanged = function(w) ... end,
}
ui:load_values(home .. "/.config/myapp/settings")
print(ui:get("size"), ui:widget("save"):text())
local d, form = mgf.ui_dialog(win, "/apps/myapp/share/myapp/prefs.ui")
if d:run() then form:save_values(path) end
d:close()
```

`ui:values()` is a table of every field's text; `ui:set(name, value)`.

**Loops of your own:** `mgf.process([ms])` handles what came in (waiting
up to `ms`), and returns true once the program is quitting.
`mgf.timer(ms, fn [, repeat])` calls `fn(id)`; `mgf.timer_stop(id)`.

## game

Achievements, stats and saves for a game in a pack (libgame; the whole
story, with the achievements file a pack declares, is in
[games.md](games.md)). LeptOS GP uses it.

```lua
local ok, game = pcall(require, "game")         -- optional: plays the same without
if ok and game.init() then
    game.unlock("first_win")                    -- true when newly: a toast says so
    game.progress("hundred_laps", game.add_stat("laps"))
end
```

| Call | |
|---|---|
| `game.init([name])` | which game: the pack's name, or from `LEPT_APP` (applaunch sets it). `true`, or `nil` and why |
| `game.name()` | its name |
| `game.unlock(id)` | `true` if unlocked now, `false` if it already was; `nil`, `"no such achievement"` |
| `game.progress(id, n)` | towards the achievement's `goal`; unlocks at it (same results) |
| `game.unlocked(id)` | `true` or `false` (`nil` if no such) |
| `game.reset([id])` | back to locked; all of them without an id |
| `game.stat(name)`, `game.set_stat(name, n)`, `game.add_stat(name [, n])` | named integers kept for the player (never set: 0); `add_stat` returns the new value, by 1 without `n` |
| `game.max_stat(name, n)`, `game.min_stat(name, n)` | keep the larger (a score) or the smaller (a time): `true` if `n` is a new best |
| `game.save_dir()`, `game.save_path(file)` | the player's save folder for this game, and a file in it |
| `game.achievements([name])` | `{ {id=, title=, description=, icon=, hidden=, goal=, progress=, unlocked=<time or false>}, ... }`, in the user's language |
| `game.info([name])` | `{ title=, achievements=, unlocked=, played=<seconds>, times=, last=<time or false>, running=<since or false> }` |

## C modules

A module can be written in C, as a shared object (`.so`) that `require`
loads with `dlopen`. A pack keeps its own in `lib/lua/`; those of the
system are in `/lib/lua/` (root's), where a library pack puts the ones
several apps share (`manifest.md`, "Library packs"). `package.cpath` is, for a pack run
with `lua --pack`:

    <pack>/lib/lua/?.so;/lib/lua/?.so

Never the working directory: anyone may have left a `.so` there.

```c
/* csrc/fast.c: require "fast" */
#include "lua.h"
#include "lauxlib.h"

static int clamp(lua_State *L)
{
    lua_Number x = luaL_checknumber(L, 1), lo = luaL_checknumber(L, 2), hi = luaL_checknumber(L, 3);
    lua_pushnumber(L, x < lo ? lo : x > hi ? hi : x);
    return 1;
}

int luaopen_fast(lua_State *L)
{
    static const luaL_Reg funcs[] = { { "clamp", clamp }, { NULL, NULL } };
    luaL_newlib(L, funcs);
    lua_pushliteral(L, "1.0");
    lua_setfield(L, -2, "_VERSION");
    return 1;
}
```

Built with the devkit, on the PC:

    leptos-cc -O2 -Wall -shared -o lib/lua/fast.so csrc/fast.c

The devkit's `lua-cmodule` template is such an app: `make` builds the
module, `make lapp` packs it, `make test` runs its tests in the simulator,
and `lua --test /apps/<name>` runs them on LeptOS.

- The module uses `/bin/lua`'s own Lua (`liblua.so.5.5`): the same
  `lua_State`, the same garbage collector. Build it against LeptOS's Lua
  5.5 headers (the devkit's) only.
- `require "a.b"` looks for `lib/lua/a/b.so` with `luaopen_a_b`, then for
  `luaopen_a_b` in `lib/lua/a.so` (several modules in one file).
  `package.loadlib(path, name)` loads a function by hand.
- A module the manifest names in `"lua": { "modules" }` that is not one
  of the built-in ones is loaded before the app starts, and its
  `_VERSION` compared, as for the others (none: not compared). A pack's
  own modules need no entry: they ship with it.
- A module that needs another library can link to `/lib`'s, or to one of
  its own pack's, which the loader finds through the module's RUNPATH
  (`$ORIGIN/...`; `shared_libraries.md`, "A pack's own libraries").
- Thread-locals (`_Thread_local`) in a module have 2 KiB to share among
  all `dlopen`ed objects (`threads.md`).
- The simulator loads a module from a second build of its source, for the
  PC (`leptos-cc --sim`, `leptos-sim --cmodules`; the devkit's
  `docs/simulator.md`, "Modules in C"). Such a module can use Lua and the
  C library. Test it on LeptOS as well.

## app

What an app needs besides drawing. `app` is written in Lua
(`src/user/apps/lua/app.lua`) and compiled into `/bin/lua`.

```lua
local app = require "app"
local gfx = require "gfx"

local settings = app.load_config({ zoom = 1, recent = {} })

function app.on_draw(win) win:fill(0, 0, 320, 200, 0x204060) end
function app.on_key(e)
    if e.pressed and e.char == "q" then app.quit() end
    return false                              -- nothing to redraw
end
function app.on_quit() app.save_config(settings) end

app.run(gfx.open(320, 200, app.title))
```

| Name | What it is |
|---|---|
| `app.name`, `app.version`, `app.title` | from the pack's manifest when run with `lua --pack` (as `applaunch` does); by hand: the script's name, `"0"` |
| `app.dir` | the pack's folder (by hand: the script's) |
| `app.asset(path)` | a file in the pack: `app.dir .. "/" .. path` |
| `app.data_dir()`, `app.config_dir()` | `~/.local/share/<name>` and `~/.config/<name>`, made if missing |
| `app.load_config([defaults])` | the settings saved last time (a table), with `defaults` for each key missing |
| `app.save_config(t)` | save them as `~/.config/<name>/config.lua`: `true`, or `nil` and why. Strings, numbers, booleans and tables of them; keys numbers or strings. The file is read back as data, in an empty environment, so it cannot run code |
| `app.tr(text)` | `text` translated: `sys.gettext(app.name)` |
| `app.after(ms, fn)`, `app.every(ms, fn)`, `app.cancel(id)` | timers, run by `app.run` |
| `app.run(win [, { frame_ms = n }])` | the loop, until `app.quit()` or the close button |
| `app.redraw()`, `app.quit()` | draw again after this event; end the loop |

`app.run` calls the functions you define, any of them left out:

| Function | When |
|---|---|
| `app.on_start(args)` | once, before the loop (`args` is `arg`) |
| `app.on_draw(win)` | when something changed; `app.run` shows the window after it |
| `app.on_frame(dt)` | every `frame_ms` (seconds since the last frame): for games and animation |
| `app.on_key(e)`, `app.on_mouse(e)` | key and mouse events (as `win:wait` gives them) |
| `app.on_resize(w, h)`, `app.on_look(e)` | the window's new size; the user's theme or font changed |
| `app.on_event(e)` | any other event |
| `app.on_close()` | the close button: return `false` to stay open |
| `app.on_quit()` | once, after the loop |

After an event, the window is drawn again unless its function returned
`false`: a mouse-move handler that changed nothing returns `false`. A
timer or a frame always draws again. mgf apps keep mgf's own loop
(`mgf.run`) and can use everything else here.

## test

Unit tests for a pack's modules, run by `lua --test`. `test` is written
in Lua (`src/user/apps/lua/test.lua`) and compiled into `/bin/lua`.

A pack keeps its tests in `tests/`, one or more `.lua` files of cases:

```lua
-- tests/view_test.lua
local test = require "test"
local view = require "view"         -- the pack's src/view.lua

test.case("a big picture is fitted", function()
    local v = view.new(function() return 800, 600 end)
    v:set_image(1600, 1200)
    test.eq(v:cur_scale(), 0.5)
end)
```

    lua --test /apps/imageview              every tests/*.lua of the pack
    lua --test /apps/imageview view_test.lua      only these (from tests/)

Each file runs in a fresh Lua, with the pack's modules on the path as
`lua --pack` gives them (a folder without a manifest: its `src/` and the
folder itself). Each case runs on its own, in order; a case that fails
does not stop the others. A line for each case, then a summary; the exit
status is 0 only if every case passed:

    view_test: PASS a big picture is fitted
    view_test: FAIL zoom keeps the point under the pointer
        /apps/imageview/tests/view_test.lua:31: .cx: got 160, want 150
    lua --test: 2 file(s), 12 case(s) passed, 1 failed

| Function | Checks |
|---|---|
| `test.case(name, fn)` | a case: `fn` is called when the file has been read |
| `test.eq(got, want [, what])` | equal: tables by their contents, as deep as they go. A failure names the first difference: `.list[2].title: got "a", want "b"` |
| `test.ok(cond [, what])` | `cond` is true |
| `test.near(got, want [, eps])` | numbers within `eps` (1e-9) |
| `test.raises(fn [, text])` | `fn` raises an error (whose message contains `text`) |
| `test.fail([what])` | fails here |

A failure names the line of the test file; an error in the code under
test shows its message and where it came from. `what` is added to the
message, for a check inside a loop. The devkit's `lua-app` template has a
test, and runs it on the PC with `make test` (in the simulator).

## daemon

The events and timers of a `lua-daemon` pack, which the daemon manager
runs (libdaemon). The whole module, the pack and the `daemon` command
are in `daemons.md`.

```lua
local daemon = require "daemon"
function daemon.on_start() daemon.every(10000, function() daemon.log("tick") end) end
function daemon.on_stop()  daemon.log("bye") end
```

| Name | What it is |
|---|---|
| `daemon.on_start`, `on_stop`, `on_pause`, `on_resume` | functions you define; any left out: nothing to do. `on_start` returning `false` or failing ends the daemon (status 1) |
| `daemon.every(ms, fn)`, `daemon.after(ms, fn)`, `daemon.cancel(id)` | timers |
| `daemon.log(...)` | a time-stamped line in the daemon's log |
| `daemon.name()` | the daemon's name (`""` by hand) |
| `daemon.quit([status])` | end the loop |
| `daemon.run()` | the loop, for a script run by hand |

## Examples on the system

- `calc` (`src/packs/calc/calc.lua`, 214 lines): a window, buttons, mouse and keys.
- `edit` (`src/packs/edit/edit.lua`): a terminal editor on `term` 1.1 (Shift+arrows), with `gfx` dialogs when they are there and the clipboard through `sys` 1.4 (`docs/edit.md`).
- `epubreader`: fonts, images, `zip`, `gfx.form` settings.
- `leptgp`: a racing game: `w:wait(ms)`, `trapezoid`, resizing, `audio`.
- `jukebox` (`src/packs/jukebox/jukebox.lua`): a music player: `audio.load`,
  `audio.levels`, a stream kept topped up; `gfx.theme`, `w:uifont`, `gfx.wait`.

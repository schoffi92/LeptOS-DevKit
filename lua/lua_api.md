# Lua on LeptOS: the modules

`/bin/lua` is Lua 5.5 with all of its standard libraries, plus five
modules of LeptOS's own:

| Module | Version | For |
|---|---|---|
| `term` | 1.0 | full-screen terminal programs: raw keys, the terminal's size |
| `gfx` | 1.4 | windows, drawing, mouse and keyboard, fonts, images, system dialogs |
| `zip` | 1.0 | reading zip archives (and `.epub` files) |
| `sys` | 1.1 | a directory, the home directory, the user's language |
| `audio` | 1.0 | playing sound |

A module is loaded with `require`; none is a global:

```lua
local gfx = require "gfx"
local ok, audio = pcall(require, "audio")      -- optional: carry on without it
```

`require` also finds Lua files: in `/lib/lua`, then in the working
directory (`?.lua`, `?/init.lua`). An app in a pack that splits itself
into several files adds its own directory first:

```lua
package.path = arg[0]:match("^(.*/)") .. "?.lua;" .. package.path
local ui = require "ui"         -- share/myapp/ui.lua, beside the script
```

Modules written in C (`.so`) cannot be
loaded: Lua is built without `dlopen`, and the five above are compiled
into `/bin/lua`.

Run a script with `lua script.lua args`, a line with `lua -e "..."`, or
start the interactive prompt with `lua`. An app made for others ships as
a `lua-app` pack (`manifest.md`).

## Versions

Each module carries its version as `_VERSION` (`gfx._VERSION` is
`"1.4"`). The minor number goes up when the module only grows: an app
written for gfx 1.1 runs on 1.4. The major number goes up when something
changes or goes away. A lua-app's manifest names the version it needs of
each module (`"lua": { "modules": { "gfx": "1.1" } }`); `/bin/lua` warns
before running an app that asks for more than the system has.

What each version added:

- gfx 1.1: `gfx.form`. gfx 1.2: `w:wait(ms)`, `gfx.clock`, `w:trapezoid`,
  `w:ellipse`, `w:clip`. gfx 1.3: resizable windows and the `resize` event.
  gfx 1.4: `gfx.screen`, `gfx.modes`, `gfx.setmode` and the `screen` event.
- sys 1.1: `sys.lang`.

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

Key names: a character is itself (`"a"`, `"A"`, `" "`, or a UTF-8 one
such as `"ő"`); the others are `"enter"`, `"tab"`, `"backspace"`,
`"escape"`, `"up"`, `"down"`, `"left"`, `"right"`, `"home"`, `"end"`,
`"insert"`, `"delete"`, `"pageup"`, `"pagedown"`, `"ctrl-a"` ...
`"ctrl-z"`; anything else is `"unknown"`. The second result is always
the raw bytes.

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
| `gfx.open(width, height [, title] [, opts])` | a window, or `nil, err`. `opts`: `{ resizable = true }` lets the user maximise it (1.3). |
| `gfx.clock()` | milliseconds since boot, a float (1.2) |
| `gfx.screen()` | `width, height` of the usable screen, below the top strip (1.4) |
| `gfx.modes()` | the screen modes the display can switch to, `{ {width=, height=}, ... }` smallest first, then the mode it is in as `width, height`. A display with no driver for its card has one mode (1.4) |
| `gfx.setmode(width, height)` | switch the screen mode: `true`, or `nil, message`. Only the logged-in user may; every window then gets a `screen` event. Users choose theirs in the Display settings, so most apps never call this (1.4) |

Methods of a window. Those that draw return the window, so calls chain:
`w:fill(...):text(...):show()`.

| Method | |
|---|---|
| `w:fill(x, y, width, height, color)` | a filled rectangle |
| `w:text(x, y, s, color [, scale])` | UTF-8 text, top-left at `x, y`; `scale` (default 1) magnifies the built-in font |
| `w:textwidth(s [, scale])` | the width `text` would draw, in pixels |
| `w:setfont(font)` | draw text with a font from `gfx.loadfont`; `nil` for the built-in font |
| `w:blit(image, x, y [, width, height])` | draw an image from `gfx.loadimage`, scaled to the rectangle (default: its own size), blending its alpha |
| `w:trapezoid(x1, y1, hw1, x2, y2, hw2, color)` | a shape with horizontal top and bottom edges: row `y1` is centred on `x1`, `hw1` pixels each side, row `y2` on `x2`, `hw2`, rows between interpolated (1.2) |
| `w:ellipse(cx, cy, rx, ry, color)` | a filled ellipse (1.2) |
| `w:clip(x, y, width, height)`, `w:clip()` | `fill`, `trapezoid` and `ellipse` draw only inside the rectangle, until lifted with `w:clip()` (1.2) |
| `w:show()` | put what was drawn on the screen |
| `w:size()` | `width, height` (they change when a resizable window is maximised) |
| `w:focus()` | ask for the keyboard focus. A new window has none until it is clicked. |
| `w:wait([ms])` | the next event, as a table; with `ms`, at most that long, then `{ type = "timeout" }` (1.2) |
| `w:close()` | close it. A window is also closed when it is garbage-collected. |

Colours are integers `0xRRGGBB`.

### Events

`w:wait()` returns a table with a `type`:

| Event | Fields |
|---|---|
| `key` | `scancode` (PC set 1: Esc `0x01`, Backspace `0x0e`, Enter `0x1c`; arrows come with `extended`), `char` (the UTF-8 character typed, in the user's keyboard layout, or `nil`), `pressed` (false on release), `shift`, `ctrl`, `alt`, `extended` |
| `mouse` | `x`, `y` (in the window), `kind` = `"move"`, `"press"` or `"release"`, `left`, `right` (buttons held) |
| `close` | the close box was clicked |
| `focus` | `focused`: the window got or lost the keyboard focus |
| `resize` | `width`, `height`: a resizable window was maximised or restored. The clip box is reset; draw everything again at the new size (1.3) |
| `screen` | `width`, `height`: the screen mode changed; the new usable screen size. A window that should fill the screen opens again at the new size (1.4) |
| `timeout` | `w:wait(ms)` ran out of time |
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

### Fonts and images

| Function | Returns |
|---|---|
| `gfx.loadfont(path, px [, mono_w])` | `font, height, ascent`, or `nil, err`. A TrueType file drawn at `px` pixels; `mono_w > 0` puts every character in a cell that wide. `height` is the line height, `ascent` the baseline from the top. |
| `gfx.loadimage(bytes)` | `image, width, height, format`, or `nil, err`. Decodes PNG, JPEG, GIF, BMP, TGA, PNM or WebP from a string (read a file with `io.open(path, "rb"):read("a")`, or an archive entry with `zip`). Images over 8 million pixels are refused. |

The system fonts are in `/usr/share/font`.

### System dialogs

Each blocks until the user closes it. Cancel gives `nil`; a dialog that
could not start gives `nil, message`.

| Function | Returns |
|---|---|
| `gfx.openfile([filter [, startdir]])` | a path. `filter`: `".png,.jpg"` or `"*"`. |
| `gfx.savefile([filter [, startdir]])` | a path |
| `gfx.pickfolder([startdir])` | a path |
| `gfx.input(prompt [, initial])` | the text typed |
| `gfx.message(text [, level [, buttons]])` | `true` for OK/Yes/Continue, `false` otherwise. `level`: `"info"`, `"warning"`, `"error"`; `buttons`: `"ok"`, `"okcancel"`, `"yesno"`, `"continueabort"`. `"\n"` starts a new line. |
| `gfx.info(text)`, `gfx.warning(text)`, `gfx.error(text)` | a message with an OK button |
| `gfx.confirm(text)` | `true` for Yes, `false` for No |
| `gfx.pickcolor([initial])` | `0xRRGGBB` |
| `gfx.pickfont([baked [, filter]])` | a font's path: the `.ttf`, or with `baked` a bitmap font made from it. `filter` `".ttf"` offers only TrueType fonts. |
| `gfx.pickfontstyle([style])` | a style: `{ family = path or "", size = px, bold = b, italic = b, color = c or nil }`; `style.filter` limits the fonts offered |
| `gfx.properties(path)` | the file-properties window for an absolute path |
| `gfx.form(ui [, valuesfile])` | `{ name = "value", ... }`: a dialog laid out in Qt Designer (1.1). `ui` is a `.ui` file's path or its XML; `valuesfile` a `key=value` file that fills the form and gets the new values on OK. All values are strings: a checkbox `"1"` or `"0"`, a colour `"rrggbb"`. The supported `.ui` subset is in `form_dialog.md`. |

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
| `sys.mkdir(path)` | `true`, or `nil, err`. A directory that already exists counts as success. Parents are not made: make each level in turn. |
| `sys.home()` | the user's home directory, from `/etc/passwd`, or `nil`. Use it instead of `os.getenv("HOME")`: an app started from the desktop gets no environment. |
| `sys.lang()` | the user's language, such as `"hu_HU"` or `"en_US"` (1.1). See `language.md`. |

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

```lua
local audio = require "audio"
local s = assert(audio.open(22050, 1, "beeper"))
local t = {}
for i = 1, 22050 do t[i] = math.floor(8000 * math.sin(2 * math.pi * 440 * i / 22050)) end
s:write(t)
s:drain()
s:close()
```

## Examples on the system

- `calc` (`src/packs/calc/calc.lua`, 212 lines): a window, buttons, mouse and keys.
- `edit` (`src/packs/edit/edit.lua`): a terminal editor on `term`, with `gfx` dialogs when they are there.
- `epubreader`: fonts, images, `zip`, `gfx.form` settings.
- `leptgp`: a racing game: `w:wait(ms)`, `trapezoid`, resizing, `audio`.

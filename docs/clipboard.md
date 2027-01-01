# The clipboard

What Ctrl+C puts away and Ctrl+V brings back, in every window: text,
files, a picture or a sound. It holds one thing at a time, and keeps it
when the program it came from has ended. Logging out empties it.

| It holds | At most |
|---|---|
| text | 4096 bytes of UTF-8 (4096 English letters) |
| files and folders, to copy or to move | 256 of them, 32 KB of names |
| a picture | 32 MB of pixels: 8 megapixels, 16384 on a side |
| a sound | 32 MB: three minutes at CD quality |

What is too long is refused, never cut short: the program says so, and
the clipboard keeps what it had.

## Using it

| Where | Copy and cut | Paste |
|---|---|---|
| Text fields and text boxes | Ctrl+C, Ctrl+X | Ctrl+V |
| Terminal | select with the mouse (a double click takes a word, a triple click a line), Ctrl+Shift+C | Ctrl+Shift+V |
| Text Editor | Ctrl+C, Ctrl+X; its own copy has no limit | Ctrl+V |
| Files | one entry or several: Ctrl+C, Ctrl+X | Ctrl+V: files are copied or moved here; text, a picture or a sound becomes a new file |
| Image Viewer | Ctrl+C: the picture, as it is turned now | |
| Paint | Ctrl+C: the whole picture | Ctrl+V: at the corner in view |
| The screen | Ctrl+PrtSc; the active window: Ctrl+Alt+PrtSc | |
| The shell | `clip` (below) | `clip -o` |
| SDL programs, NetSurf | text, with their own keys | text |

- **Terminal.** Ctrl+C there still stops the program. Several lines
  paste as if typed, so the shell runs each one as it comes; a program
  that asks (`ESC [ ? 2004 h`, bracketed paste) is told where a paste
  begins and ends. Control characters are left out of what is pasted.
- **Files.** Select several entries with Ctrl+click, Shift+click or
  Ctrl+A. A name that is taken gets `-copy` before its ending
  (`photo-copy.jpg`). What could not be moved stays cut, and one message
  lists what went wrong. A copied item can be pasted again; a moved one is
  gone from the clipboard.
- **Paint** has a canvas of 512 x 512 at most: a larger picture is made
  smaller to fit, and the status line says so.

## The command

```
clip TEXT...               copy the text
clip                       copy the standard input:  ls | clip
clip --files FILE...       copy files, for Files to paste
clip --files --cut FILE... ... to move
clip --image PICTURE       copy a picture (PNG, JPEG, GIF, BMP, TGA, PNM, WebP)
clip --sound FILE.wav      copy a sound
clip -o [FILE]             what is there, to the output or FILE: text, a name
                           a line, a PNG, a WAV
clip -i                    what is there, in words; 1 if it is empty
clip --clear               empty it
```

## From programs

| Where | |
|---|---|
| C, libgfx 2.7 | `clip.h` (`<lept/clip.h>` in the DevKit): `clip_set_text`, `_files`, `_image`, `_sound`; `clip_get_text`, or `clip_open`, `clip_close` for any kind; `clip_get_info` |
| Lua | `sys.clipboard`, `sys.setclipboard` (text); `gfx.clipimage`, `img:copy` (pictures); `audio.clipboard`, `audio.setclipboard` (sounds): `lua_api.md` |
| MGF, form dialogs | the fields do it themselves |
| SDL 2 | `SDL_GetClipboardText`, `SDL_SetClipboardText` |

```c
struct clip_data d;
if (clip_open(&d, CLIP_KIND_IMAGE) == CLIP_KIND_IMAGE) {
    /* d.info.width, d.info.height, d.pixels: RGBA */
    clip_close(&d);
}
```

`clip_get_info` gives a serial number that changes with every change: keep
it to tell whether the clipboard still holds what you put there.

## How it works

`clipd` holds the item. A list of files is only their names; whoever
pastes does the copying.

- **Whose it is.** The session's user and root may use it; anyone else
  gets `RAT_EPERM`. The service name `clip` is a system one, which only
  root may take: otherwise another user's program could take it first and
  be handed everything copied. So the greeter starts `clipd` as root with
  the user's numbers (`clipd 1000 100`); it takes the name and becomes that
  user for good.
- **The data** goes through shared memory that the caller makes and
  grants. `clipd` first copies an item into memory of its own and checks
  it there, where the caller can no longer change it: text without NULs,
  absolute paths, a picture whose size fits its pixels, a WAV header. For
  a paste the caller gives the room, and `clipd` maps it with
  `RAT_SHM_WRITABLE`, so memory it may not write to is refused instead of
  ending it.
- **A change during a paste** is noticed by the serial number
  (`RAT_EAGAIN`), and `clip_open` asks again.
- **Older programs**, built when the clipboard held 255 bytes, still work.
  They see a short text or a single file; for anything else the clipboard
  looks empty to them, rather than cut.

## Tests

- `cliptest`, a boot test: every kind there and back, the limits, what must be
  refused, another user, old programs, the `clip` command, and that a user
  cannot take the name. It also runs `cliptest.lua` (the Lua calls) and
  `filer --test` (several files copied, moved and thrown away, name
  clashes, pasting text and a picture).
- `make sim-check`: `cliptest.lua`, a paste into the Terminal and a line
  copied from it with the mouse, text to and from the PC's clipboard.

Source: `src/user/programs/clipd`, `src/user/lib/clip.{h,c}`,
`src/user/apps/clip`, `src/user/apps/filer/fileops.c`.

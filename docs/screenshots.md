# Screenshots

| Keys | What is saved |
|---|---|
| PrtSc | the whole screen |
| Alt+PrtSc | the active window, with its title bar and frame |
| Shift+PrtSc | the whole screen, asking where to save it (the Save dialog) |
| Ctrl+PrtSc | the whole screen, onto the clipboard instead of into a file |
| Ctrl+Alt+PrtSc | the active window, onto the clipboard |

The picture goes to `~/Pictures/Screenshot-YYYY-MM-DD-HHMMSS.png`, and
the folder is made if it is missing. A shutter click plays and "Screenshot
saved" shows in the strip for three seconds. The pointer is never in the
picture. While the password prompt is up, or the screen is locked, the
keys do nothing.

## The command

```
screenshot [-w] [-a | -c] [-d SECONDS] [-q] [FILE]
```

| Option | |
|---|---|
| `-w` | the active window with its frame, not the whole screen |
| `-a` | ask where to save it (the Save dialog); `.png` is added if missing |
| `-c` | onto the clipboard (`clipboard.md`), not into a file |
| `-d SECONDS` | wait first, to open a menu, say |
| `-q` | quietly: no sound and no note in the strip |
| `FILE` | where to save it, instead of `~/Pictures/...` |

It prints the name of the file it wrote. Only the desktop's user (and
root) may take screenshots, so it works from that user's Terminal, not over
`telnet` as someone else.

## How it works

1. **The keys.** The display server sees PrtSc. A PS/2 keyboard sends
   Alt+PrtSc as a different key, SysRq (scancode 0x54), and the server
   takes that as Alt+PrtSc too. The server does not start programs itself:
   it passes the key on to the desktop window as `WIN_EVENT_HOTKEY`
   (`WIN_HOTKEY_SHOT_SCREEN`, `_WINDOW` or `_ASK`; `WIN_HOTKEY_COPY_SCREEN`
   or `_WINDOW` with Ctrl), the way Super+E reaches it. The desktop then
   runs `screenshot` with `-w`, `-a` or `-c`.
2. **The pixels.** `screenshot` calls `gfx_screenshot` (libgfx 2.3). That
   sends `WIN_SHOT` to the display server (`rat/window.h`):
   - First it asks for the size only.
   - Then it makes a shared memory object that big and grants it to the
     server writable, and asks again with the object's id.
   - The server copies from its back buffer, which holds exactly what is
     on the screen. For the active window it copies the window's outline.
     The pointer is drawn into that buffer (unless the graphics card draws
     it), so the server redraws the area under it without the pointer for
     the moment of the copy.
3. **The file.** `image_save_png` (libimage 1.1) writes the PNG. It is
   LeptOS's own small encoder, with zlib doing the compression:
   - Each row gets whichever of PNG's five filters makes its bytes
     smallest.
   - The compressed data goes out in 64 KiB IDAT chunks.
   - A picture with no transparent pixel is written as RGB, a quarter
     smaller.

### Safety

- **Who may.** Only the session's user (the owner of the desktop window)
  and root may take a screenshot. Anyone else gets `RAT_EPERM`.
- **The password prompt.** While the prompt is up, every request gets
  `RAT_EBUSY`, so its contents are never copied.
- **A read-only buffer.** The client could grant the buffer read-only.
  The server would then fault writing into it and take the whole desktop
  down with it. So the server maps the buffer with `RAT_SHM_WRITABLE`, a
  flag on the object's id that is new in the kernel:
  - It means "map this writable, or refuse".
  - A read-only grant then gets `RAT_EPERM`, and nothing is written.
  - The flag is bit 63 of the id. Real ids are small numbers, so older
    programs never set it by accident.
- **The size changing.** The screen can change size between the two
  calls (a new mode, the window resized). Then the server finds the buffer
  too small and refuses it (`RAT_EINVAL`), and the client asks again.

## From programs

| Where | |
|---|---|
| C, libgfx | `gfx_screenshot_size(what, &w, &h)`, `gfx_screenshot(what, pixels, max_pixels, &w, &h)`; `what` is `WIN_SHOT_SCREEN` or `WIN_SHOT_ACTIVE`; XRGB pixels (`gfx_api.md`) |
| C, libimage | `image_save_png(path, width, height, rgba, stride)`: any RGBA picture as PNG (`lib/image.h`) |
| Lua, gfx 1.7 | `gfx.screenshot(["screen" or "window"])` gives an image, width and height; `img:savepng(path)` saves any image (`lua_api.md`) |

```lua
local gfx = require "gfx"
local shot = assert(gfx.screenshot())
shot:scale(320, 240):savepng("/tmp/thumb.png")
```

## The sound

`/usr/share/sounds/screenshot.wav` is a camera shutter: two clicks 90 ms
apart. It is synthesized by `tools/sounds/shutter.py`, so it is LeptOS's
own and anyone can make it again.

## Tests

- `screenshot --test`, a boot test. It checks:
  - PNG files written and read back identical: RGB, RGBA, and a noisy
    picture big enough to need many IDAT chunks;
  - the PNG writer's errors;
  - `WIN_SHOT`: the screen's size, a full copy with every pixel written,
    the active window;
  - the refusals: a buffer too small, an unknown kind, a read-only buffer
    (after which the display must still answer);
  - the whole command, `screenshot -q FILE`.
- `gfximagetest.lua`: `img:savepng` read back, and `gfx.screenshot`.

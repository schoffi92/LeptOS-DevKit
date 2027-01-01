# C apps on LeptOS: gfx and the other libraries

A C app for LeptOS is an ordinary POSIX program: `main`, the C library
(newlib, with LeptOS's POSIX layer: files, sockets, `posix_spawn`,
`poll`, terminals), and LeptOS's own libraries for windows, images and
sound. Apps are linked dynamically against the libraries in `/lib`.
Build one with the devkit (`leptos-cc -o app main.c -lgfx`) or on LeptOS
with TinyCC (`tcc -o app main.c -lgfx`, `tinycc.md`).

## The libraries

| Link with | Header | For |
|---|---|---|
| (always) `-lc` | `<stdio.h>`, `<unistd.h>`, `<sys/socket.h>`, ... | the C library and POSIX |
| `-lgfx` | `<gfx.h>`, `<audio.h>` | windows, drawing, events, fonts, system dialogs; sound playback |
| `-limage` | `<image.h>` | decoding PNG, JPEG, GIF, BMP, TGA, PNM, WebP to RGBA |
| `-laudiodec` | `<audiodec.h>` | decoding WAV, MP3, FLAC, Ogg Vorbis |
| `-lz` | `<zlib.h>` | zlib |
| `-lcjson` | `<cJSON.h>` | JSON |
| `-llua` | `<lua.h>`, `<lauxlib.h>`, `<lualib.h>` | embedding Lua 5.5 |
| `-lwebp`, `-lffi`, `-lmonocypher` | `<webp/decode.h>`, `<ffi.h>`, `<monocypher.h>` | WebP, libffi, Monocypher |
| `-lgfx` | `<lept/utf8.h>`, `<lept/uitheme.h>`, `<lept/uifont.h>`, `<lept/textfield.h>`, `<lept/xml.h>`, `<lept/uiform.h>`, `<lept/padcfg.h>`, ... | the rest of libgfx: UTF-8, the user's theme and font, a text field's editing, XML and Qt Designer forms, settings files |
| `-ltls` | `<lept/tls.h>`, `<lept/httpc.h>`, `<openssl/ssl.h>` | TLS and HTTP clients; a subset of OpenSSL 3's client API |

Every other library of `/lib` (MGF's widgets, liblept2d, libsound,
libcurl, libpng, libjpeg, FreeType, expat, Ogg and Vorbis, SDL 2, OpenGL,
FFmpeg, dav1d, libtcc, ...) has its headers in the devkit too, and a pkg-config file: the devkit's `docs/libraries.md`. The
libraries' versions are in `shared_libraries.md`.

**The theme and the font.** `ui_theme_load(&t)` reads the user's theme
(`~/.config/appearance`), and `gfx_default_font(w, &font)` gives a window
the user's chosen font; size text with `gfx_font_scale` and
`gfx_text_width`, not a fixed cell. Both are in `libgfx.so`, for POSIX
programs too.

**The stack.** `main` runs on a 16 KiB stack unless the program asks for
more. A program with deep recursion or big local arrays says how much it
needs:

```c
const size_t posix_stack_size = 256 * 1024;
```

Keep large things (a `struct gfx_font` is about 520 KB) static or on the
heap.

## A window

```c
#include <gfx.h>

int main(void)
{
    struct gfx_window w;
    if (gfx_open(&w, 320, 200, "Hello") < 0)
        return 1;                       /* no display */
    gfx_request_focus(&w);
    int x = 20;
    for (;;) {
        gfx_fill(&w, 0, 0, w.width, w.height, 0x202830);
        gfx_text(&w, x, 80, "Hello, LeptOS", 0xFFFFFF, 2);
        gfx_show(&w);

        struct gfx_event ev;
        gfx_wait(&w, &ev);
        if (ev.type == WIN_EVENT_CLOSE)
            break;
        if (ev.type == WIN_EVENT_KEY && ev.key.pressed && ev.key.ch == 'q')
            break;
        if (ev.type == WIN_EVENT_MOUSE && ev.kind == WIN_MOUSE_PRESS)
            x = ev.x;
    }
    gfx_close(&w);
    return 0;
}
```

A window is a buffer of pixels shared with the display server. Draw into
it (or write `w.pixels` directly), then `gfx_show` sends what changed.
Nothing is called back: the program loops on `gfx_wait`. Colours are
`0xRRGGBB`.

### Opening and closing

| Function | |
|---|---|
| `int gfx_open(w, width, height, title)` | a window; 0, or a negative error (no display) |
| `int gfx_open_at(w, x, y, width, height, title)` | the same, at a wished position |
| `int gfx_open_resizable(w, width, height, title)` | one the user can maximise and restore: see `WIN_EVENT_RESIZE` |
| `int gfx_open_dialog(w, width, height, title)` | a fixed-size dialog: only a close box in its title bar |
| `int gfx_open_modal(w, width, height, title)` | the same for a program that is a dialog of the one that started it and waits for it: that program's windows (or, if it runs in a terminal, the terminal) stay behind it and take no clicks |
| `int gfx_open_plain(w, x, y, width, height, title)` | a borderless overlay on top (a menu, a tooltip); close it when it loses the focus |
| `int gfx_screen_size(&width, &height)` | the usable screen size, below the top strip |
| `int gfx_screen_modes(&reply)` | the modes the display can switch to, and the one it is in (`struct win_modes_reply`, `rat/window.h`); `docs/display.md` |
| `int gfx_screenshot_size(what, &w, &h)` | the size of a screenshot now: `what` is `WIN_SHOT_SCREEN` or `WIN_SHOT_ACTIVE` (the focused window with its frame) (2.3) |
| `int gfx_idle_ms(&ms)` | milliseconds since the last key or mouse movement (`WIN_IDLE`); the session's user and root only (2.4); `docs/screen_lock.md` |
| `int gfx_screenshot(what, pixels, max_pixels, &w, &h)` | copy it into `pixels` (XRGB, rows without padding), which holds `max_pixels`; `RAT_EINVAL` if too small, `RAT_EPERM` for anyone but the session's user and root, `RAT_EBUSY` while the password prompt is up (2.3); `docs/screenshots.md` |
| `int gfx_set_screen_mode(width, height)` | switch the screen mode: the logged-in user and root only. Users choose theirs in the Display settings, so most apps never call this. |
| `void gfx_close(w)` | close it |
| `int gfx_request_focus(w)` | ask for the keyboard focus. A new window has none until clicked; dialogs ask on opening. |
| `int gfx_capture_pointer(w, mode)` | what the pointer does over the window: `GFX_POINTER_HIDE` hides it over the content; `GFX_POINTER_RELATIVE` holds it (hidden, still) and sends every movement as a `WIN_MOUSE_MOVE` with `dx`, `dy`: a game's mouse look. Only for the focused window (`RAT_EBUSY`); the server lets go when the window loses the focus, on a Super key, the lock or the password prompt, and sends `WIN_EVENT_CAPTURE`. 0: neither (2.6) |
| `int gfx_warp_pointer(w, x, y)` | put the pointer at (x, y) in the focused window; the window gets a `WIN_MOUSE_MOVE` there (2.6) |
| `int gfx_set_title(w, title)` | another title (31 bytes at most) (2.8) |

`struct gfx_window` has `width`, `height` and `pixels` (XRGB, `width`
pixels per line) for the program to use.

`gfx.h` also has calls for the desktop and the lock screen
(`gfx_open_desktop`, `gfx_grab`, `gfx_set_appearance`) and the general
`gfx_file_dialog` behind the file dialogs; apps do not need them.

### Drawing

| Function | |
|---|---|
| `void gfx_fill(w, x, y, width, height, color)` | a filled rectangle, clipped to the window |
| `void gfx_text(w, x, y, s, color, scale)` | UTF-8 text, top-left at `x, y`, in the window's font; `scale` magnifies a bitmap font |
| `int gfx_text_width(w, s, scale)` | the width `gfx_text` would draw |
| `int gfx_font_scale(w)` | the scale for ordinary UI text in the current font: 1 for an anti-aliased font, 2 for the built-in one |
| `void gfx_blit(w, dx, dy, dw, dh, rgba, sw, sh)` | an RGBA image (`sw`×`sh`, 4 bytes a pixel, R G B A) scaled into the rectangle, alpha-blended |
| `void gfx_scale(w, clip, dx, dy, dw, dh, src, sw, sh, stride, smooth)` | a picture that changes all the time (a game's or a film's frames; `0x00RRGGBB` pixels, `stride` of them a row) at any size, smoothed or with sharp edges, only inside the box `clip` (`NULL`: the whole window) (2.10) |
| `int gfx_fit(sw, sh, w, h, mode, &x, &y, &fw, &fh)` | where such a picture goes in a box of `w` x `h`: `GFX_FIT_NONE` (its own size), `GFX_FIT_KEEP` (as big as fits, proportions kept), `GFX_FIT_FILL` (2.10) |
| `void gfx_damage(w, x, y, width, height)` | after writing `w.pixels` directly: mark the rectangle changed |
| `void gfx_show(w)` | send everything changed since the last call to the screen |

### Events

| Function | |
|---|---|
| `void gfx_wait(w, &ev)` | wait for the next event |
| `uint64_t gfx_event_ms()` | when the last mouse event was made, in milliseconds of `sys_clock`: time double clicks with it, not with the clock, which says when a busy program came to handle them |
| `void gfx_wait_timeout(w, &ev, ms)` | the same, for at most `ms` milliseconds (then `GFX_EVENT_TIMEOUT`) |
| `int gfx_key_utf8(&ev.key, out)` | the character a key typed, as UTF-8 in `out[5]`; returns its length, 0 for none |

`ev.type` is one of:

| Type | Fields of `struct gfx_event` |
|---|---|
| `WIN_EVENT_KEY` | `key.scancode` (PC set 1), `key.pressed` (0 on release), `key.extended` (arrows and the like), `key.modifiers` (`INPUT_MOD_SHIFT`, `_CTRL`, `_ALT`, `_ALTGR`, `_CAPS`), `key.ch` (the Unicode character typed in the user's layout, 0 for none), `key.ascii` |
| `WIN_EVENT_MOUSE` | `x`, `y` (in the window), `kind` (`WIN_MOUSE_MOVE`, `_PRESS`, `_RELEASE`, `_WHEEL`), `buttons` (`INPUT_BUTTON_LEFT`, `_RIGHT`, `_MIDDLE` held); for `WIN_MOUSE_WHEEL`, `wheel`: the notches, positive towards the user (scroll down). The wheel goes to the window under the pointer, focused or not. For `WIN_MOUSE_MOVE`, `dx`, `dy`: how far it moved (2.6; while the window holds the pointer, only these change) |
| `WIN_EVENT_CAPTURE` | `captured` 0: the server let go of the pointer this window held (`gfx_capture_pointer`); ask again to take it back, e.g. on the next click (2.6) |
| `WIN_EVENT_CLOSE` | the close box was clicked |
| `WIN_EVENT_FOCUS` | `focused`: got (1) or lost (0) the keyboard focus |
| `WIN_EVENT_RESIZE` | `width`, `height`: a resizable window was maximised or restored. It already has its new size and pixels (the old picture top-left): draw everything again, then `gfx_show`. |
| `WIN_EVENT_SCREEN` | `width`, `height`: the screen mode changed; the new usable screen size. Windows that filled the screen (the desktop, maximised ones) also get `WIN_EVENT_RESIZE` for their new size. |
| `WIN_EVENT_LOOK` | the user changed the theme (`theme` names it): redraw if you follow it |
| `GFX_EVENT_TIMEOUT` | `gfx_wait_timeout` ran out of time |
| anything else | ignore it |

### Fonts

The built-in font is a small bitmap font (drawn at scale 2 for UI text).
Others are in `/usr/share/font`: TrueType (`.ttf`) and LeptOS bitmap
fonts (`.rfn`, `.rfn2`).

| Function | |
|---|---|
| `int gfx_load_font(path, &font)` | load a `.rfn`/`.rfn2` bitmap font; 0, or a negative error |
| `void gfx_set_font(w, &font)` | draw text with it; `NULL` for the built-in font. The font must outlive its use. |
| `int gfx_bake_font(ttf, out, mono_w)` | make a 16-pixel `.rfn2` from a TrueType font (`mono_w` 0 keeps its own widths) |
| `int gfx_pick_font(out, sz)` | the font dialog: a font's path, TrueType fonts baked for a 16-pixel line |
| `int gfx_pick_font_src(out, sz)`, `gfx_pick_font_src_filter(filter, out, sz)` | the font dialog, giving the font's own file (`.ttf`) |

The user's chosen UI font and size are in their appearance settings; see
how the system apps adopt them in `rat/appearance.h`.

### System dialogs

Each runs a helper program and blocks until the user is done. They
return 0 on OK (filling `out`), 1 on Cancel, or a negative error.

| Function | |
|---|---|
| `gfx_open_file(filter, startdir, out, sz)`, `gfx_save_file(...)`, `gfx_pick_folder(startdir, out, sz)` | file dialogs. `filter`: `".png,.bmp"` or `"*"`; `startdir` an absolute path or `NULL` (the user's home); when saving it may end in a file name, which is offered, and the dialog asks before it gives back the name of a file that exists. |
| `int gfx_message(level, buttons, msg)` | `level` `"info"`, `"warning"`, `"error"`; `buttons` `"ok"`, `"okcancel"`, `"yesno"`, `"continueabort"`. Returns 0 for OK/Yes/Continue, 1 for the other button. `"\n"` in `msg` starts a new line. |
| `gfx_info(msg)`, `gfx_warning(msg)`, `gfx_error(msg)` | a message with OK |
| `int gfx_confirm(msg)` | 1 for Yes, 0 for No |
| `gfx_input(prompt, initial, out, sz)` | one line of text |
| `gfx_pick_color(initial, &rgb)` | a colour |
| `gfx_pick_font_style(&style)`, `gfx_pick_font_style_filter(&style, filter)` | a `struct gfx_font_style`: font, size, bold, italic, colour |
| `gfx_form(ui, values, out, sz)` | a dialog laid out in Qt Designer (`form_dialog.md`); `out` gets `key=value` lines. `gfx_form_get(out, name, val, sz)` picks one. Returns -2 if the form itself is bad. |
| `gfx_show_properties(path)` | the file-properties window |

### Notifications

A notification is a toast in the bottom-right corner of the screen: an
icon, the app's name, a title and a line or two, for a few seconds. The
session's notification service, `notifyd` (in `/etc/session`), shows it;
it stays above every window without taking the keyboard, a click puts it
away, the pointer resting on it holds it, and none shows over the lock
screen. Up to four are on screen; more wait their turn. (2.5)

| Function | |
|---|---|
| `int gfx_notify(title, body, icon)` | `body` (a `"\n"` starts a line) and `icon` (an image's path: PNG, JPEG...) may be `NULL`. 0 when shown; `RAT_ENOENT` when the session has no notification service (a login over the network) |
| `int gfx_notify_full(app, title, body, icon, ms)` | the same, with the app's name (shown above the title) and the time it stays (0: 5 s, at most 60 s) |

From the shell: `notify [-a app] [-i icon] [-t ms] [-w seconds] title
[body]`; from Lua: `gfx.notify` (`lua_api.md`). The protocol, for a
program that would show them some other way, is `rat/notify.h`.

## Images: libimage

```c
#include <image.h>
int err;
struct image *im = image_load("picture.png", &err);
if (!im) { fprintf(stderr, "%s\n", image_strerror(err)); return 1; }
gfx_blit(&w, 0, 0, im->width, im->height, im->pixels, im->width, im->height);
image_free(im);
```

`image_load(path, &err)` and `image_load_memory(data, len, &err)` give RGBA
pixels (`width`, `height`, `pixels`, `format`); `image_info_memory` reads
only the size. Errors: `IMAGE_EOPEN`, `IMAGE_EFORMAT`, `IMAGE_EDAMAGED`,
`IMAGE_ETOOBIG` (over 50 million pixels), `IMAGE_ENOMEM`. Link with
`-limage`.

## Sound: audio and libaudiodec

`<audio.h>` (in libgfx) plays 16-bit samples through the system's mixer:

| Function | |
|---|---|
| `int audio_open(&s, rate, channels, name)` | a stream; `name` shows in the volume mixer |
| `int64_t audio_write(&s, frames, count)` | write `count` frames (interleaved `int16_t`); waits for room |
| `uint32_t audio_space(&s)` | frames that fit without waiting |
| `int audio_drain(&s, timeout_ms)` | wait until everything is played |
| `int audio_set_volume(&s, v)` | 0..256 |
| `int audio_close(&s)` | |

`<audiodec.h>` (`-laudiodec`) decodes files: `audiodec_open(path, &err)`,
`audiodec_info` (rate, channels, length), `audiodec_read_s16(d, out,
frames)`, `audiodec_seek`, `audiodec_close`. `/bin/play`
(`src/user/apps/play`) uses both.

## Examples on the system

- `src/packs/tests/tcc/window.c` (33 lines): a window, pixels written directly, text, the event loop.
- `src/user/apps/monitor`: a full window app (graphs, a process list, buttons), and its pack in `src/packs/monitor`.
- `src/user/apps/argecho`, `cat`: the smallest console programs.

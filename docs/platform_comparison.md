# LeptOS, Linux and Windows compared

What a program can count on, on a freshly installed system: the layers
each system is built from, and what LeptOS offers in place of the Windows
APIs a program may be written for (MFC, XInput, XAudio2, DirectDraw,
Direct3D, ...).

The LeptOS column comes from this devkit (`include/`, `lib/`, `docs/`).
The Windows and Linux columns describe a clean Windows 11 and a default
Ubuntu 24.04 desktop, from general knowledge; other Linux distributions
differ in details.

In short: a fresh LeptOS covers the basics (windows, 2D drawing, keyboard
and mouse, sound output, image, audio and video decoding, sockets). It has
no GPU 3D, no gamepads, no audio capture and no in-window widget toolkit.
The closest stand-ins are SDL 2 for DirectX-style programs, OpenGL 1.1 in
software for Direct3D, and drawing your own controls plus the system
dialogs for MFC.

## The layers

| Layer | Windows 11 | Linux desktop | LeptOS 2027.1 |
|---|---|---|---|
| Kernel | NT, many CPUs | Linux, many CPUs | Its own kernel; services such as mountd, inputd, audiod and the display server run as separate programs. **One CPU**: threads take turns |
| Programs | PE, DLLs | ELF, `.so` | ELF, `.so` through `/lib/ld.so` |
| C library | UCRT | glibc | newlib plus LeptOS's POSIX layer. No `fork`, only `posix_spawn` |
| Windowing | win32k + DWM | X11 or Wayland | The display server: each window is a pixel buffer shared with it (`libgfx`) |
| GPU drivers | WDDM, D3D, Vulkan and GL from the vendor | Mesa (GL 4.6, Vulkan) | **None.** OpenGL 1.1 drawn in software |
| Sound | Audio service (WASAPI) | PipeWire (+ ALSA) | `audiod`, output only |
| Input | Raw Input, HID, gamepads | evdev / libinput, gamepads | `inputd`: keyboard and mouse only |
| Filesystem | NTFS | ext4 / btrfs | RatFS (names up to 123 characters) |
| Installing apps | MSI / MSIX | deb / rpm / Flatpak | Signed `.lapp` packs (`pkg install`, [`docs/manifest.md`](manifest.md)) |
| Compiler on the system | none | usually none | **TinyCC** (`/bin/tcc`, [`docs/tinycc.md`](tinycc.md)) and Lua 5.5 |

## What replaces each Windows API

| Windows (fresh install) | Linux equivalent | LeptOS equivalent |
|---|---|---|
| **MFC** (not in the OS: `mfc140.dll` comes with the VC++ runtime), Win32 controls, WinForms (.NET 4.8 is built in) | GTK 3/4 (Qt on KDE) | **No widget toolkit.** Draw controls yourself with `gfx`, using the user's theme colours (`gfx.theme`, `rat/appearance.h`). The system dialogs cover file, folder, message, input, colour and font ([`docs/gfx_api.md`](gfx_api.md)). Forms come from Qt Designer `.ui` files through `gfx_form` ([`docs/form_dialog.md`](form_dialog.md): text, number, checkbox, list, slider, colour and path fields; no tabs or multi-line text). Borderless pop-ups (`gfx_open_plain`) can serve as menus |
| GDI, GDI+, Direct2D | Cairo, Skia | `gfx_fill`, `gfx_text`, `gfx_blit` (scaled, alpha-blended), and direct pixel access (`w.pixels` + `gfx_damage`). Lua adds `trapezoid`, `ellipse` and `clip`. No anti-aliased shapes or paths |
| DirectWrite | FreeType, HarfBuzz, Pango | Bitmap fonts (`.rfn`, `.rfn2`); TrueType fonts are converted to `.rfn2` with `gfx_bake_font`. `libfreetype.so` is present but has no header in the devkit |
| **DirectDraw** (still built in, emulated) | X11/Wayland shared memory, SDL surfaces | Write the window's pixel buffer directly, or use SDL 2 surfaces and its software renderer ([`docs/sdl2.md`](sdl2.md)). Screen modes via `gfx_set_screen_mode` (the logged-in user or root). Fullscreen is a borderless window over the desktop |
| **Direct3D 9/11/12** (D3DX is not included) | OpenGL 4.6 / Vulkan on the GPU | **OpenGL 1.1 fixed-function in software** ([`docs/opengl.md`](opengl.md)): all of 1.1 plus GLU, through SDL (`SDL_WINDOW_OPENGL`) or `<GL/lept.h>`. No shaders, no GL 2.0 or later, no GL ES, no Vulkan. A clean Windows with only the basic display driver also falls back to software OpenGL 1.1 |
| DXGI (swap chain, vsync) | EGL / GLX | `SDL_GL_SwapWindow` with `SDL_GL_SetSwapInterval` (paces to 60/n frames a second), or `lglCopyToXRGB` + `gfx_show` |
| **XInput 1.4** (built in), DirectInput 8, GameInput | evdev, SDL GameController | **None.** No gamepad of any kind; SDL reports no joysticks or controllers. Keyboard (PC scancodes, typed characters in the user's layout) and a three-button mouse with a wheel. No pointer capture, no custom cursors |
| **XAudio2 2.9** (built in), WASAPI, DirectSound | PipeWire / PulseAudio, ALSA, SDL audio | `audio.h`: 16-bit sample streams at any rate, mono or stereo, mixed system-wide and listed in the volume mixer. Or SDL's audio callback, or Lua's `audio` module. **No recording, no 3D sound (X3DAudio), no effects**: mix and pan in your own code |
| Media Foundation, DirectShow | GStreamer, FFmpeg | **FFmpeg 9.1** libraries, dav1d for AV1, and `ffplay` as the Video Player ([`docs/video.md`](video.md)). No hardware decoding, and no `https://` in FFmpeg |
| Decoding sound files | GStreamer, libsndfile | `libaudiodec`: WAV, MP3, FLAC, Ogg Vorbis |
| WIC (images) | gdk-pixbuf, libpng, libjpeg | `libimage`: reads PNG, JPEG, GIF, BMP, TGA, PNM, WebP; writes PNG. libpng, libjpeg and libwebp are present (only WebP has headers) |
| Winsock | BSD sockets | POSIX sockets (TCP, UDP), `getaddrinfo`, `poll` |
| WinHTTP / WinINet + Schannel | libcurl + OpenSSL / GnuTLS | `libcurl.so` and `libtls.so` are in `/lib`, **but the devkit has no headers for them yet** |
| CNG / BCrypt | OpenSSL libcrypto | Monocypher (Ed25519, X25519, ChaCha20, BLAKE2b, ...) |
| Registry | dconf / GSettings, `~/.config` | Plain files in `~/.config/<app>/`. `regd` only tracks installed packs |
| DLLs, `LoadLibrary`, COM | `.so`, `dlopen` | `dlopen` / `dlsym` and libffi. No COM-style component model |
| Win32 threads | pthreads | pthreads and semaphores (at most 64 threads, one CPU; [`docs/threads.md`](threads.md)) |
| `CreateProcess` | `fork` / `exec` | `posix_spawn` |
| Clipboard | X11 / Wayland selections | `clipd`: text only, up to 255 bytes |
| Translations (MUI) | gettext | gettext (`libintl`, Lua `sys.gettext`) |
| Screenshots | GDI / Desktop Duplication | `gfx_screenshot` (the logged-in user only; [`docs/screenshots.md`](screenshots.md)) |
| JSON / zip | WinRT JSON | cJSON, zlib, Lua `zip` |
| OpenCL, DirectCompute, CUDA | OpenCL via Mesa | None |
| Scripting (PowerShell) | Bash, Python | Lua 5.5 (`/bin/lua` with `gfx`, `sys`, `term`, `zip`, `audio`; [`lua/lua_api.md`](../lua/lua_api.md)), also embeddable through `liblua` |

## Porting a DirectX or MFC program

- **Games:** move to **SDL 2** plus **OpenGL 1.1** fixed-function at a
  modest resolution, since everything is drawn on the CPU. That covers
  DirectDraw and Direct3D.
  - **Sound:** replace XAudio2 with SDL's audio callback or `audio.h`,
    and do 3D panning yourself.
  - **Input:** replace XInput with keyboard controls; there is nothing to
    map a gamepad to.
- **Tools and editors (MFC):** draw the main window with `gfx` (or write
  it in Lua). Use the system dialogs and Qt Designer forms for settings,
  and theme colours so it matches the system. `examples/meshview` follows
  this pattern.
- **No LeptOS equivalent:** shaders, Vulkan, gamepads, audio capture, and
  a text box or widget toolkit. A program that can't work without one of
  these can't be ported as it stands.

## Contradictions in these docs

- [`docs/c-apps.md`](c-apps.md) says "Threads: not yet", but [`docs/threads.md`](threads.md) says
  pthreads are complete, and SDL's thread support is built on them.
- [`docs/sdl2.md`](sdl2.md) says there is no mouse wheel because the window protocol
  lacks wheel events. But `gfx.h` has `WIN_MOUSE_WHEEL` and Lua `gfx` 1.6
  has a `wheel` event, so either SDL's backend doesn't pass it on yet or
  the SDL doc is out of date.

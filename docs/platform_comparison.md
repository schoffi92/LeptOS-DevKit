# LeptOS, Linux and Windows compared

What a program can count on, on a freshly installed system: the layers
each system is built from, and what LeptOS offers in place of the Windows
APIs a program may be written for (MFC, XInput, XAudio2, DirectDraw,
Direct3D, ...).

The LeptOS column comes from this devkit (`include/`, `lib/`, `docs/`).
The Windows and Linux columns describe a clean Windows 11 and a default
Ubuntu 24.04 desktop, from general knowledge; other Linux distributions
differ in details.

In short: a fresh LeptOS covers the basics (windows, 2D drawing, keyboard,
mouse and game pads, sound output, image, audio and video decoding,
sockets, TLS and HTTP). It has no GPU 3D, no audio capture and no
in-window widget toolkit. The closest stand-ins are SDL 2 for
DirectX-style programs (game controllers included), OpenGL 1.1 in software
for Direct3D, and drawing your own controls plus the system dialogs for
MFC. Every library has its headers in the devkit, with pkg-config files
and a CMake toolchain file (`libraries.md`).

## The layers

| Layer | Windows 11 | Linux desktop | LeptOS 2027.1 |
|---|---|---|---|
| Kernel | NT, many CPUs | Linux, many CPUs | Its own kernel; services such as mountd, inputd, audiod and the display server run as separate programs. **One CPU**: threads take turns |
| Programs | PE, DLLs | ELF, `.so` | ELF, `.so` through `/lib/ld.so` |
| C library | UCRT | glibc | newlib plus LeptOS's POSIX layer: all of POSIX.1-1990 (`fork`, `exec`, record locks, FIFOs, set-user-ID), much of the later editions (`docs/posix.md`) |
| Windowing | win32k + DWM | X11 or Wayland | The display server: each window is a pixel buffer shared with it (`libgfx`) |
| GPU drivers | WDDM, D3D, Vulkan and GL from the vendor | Mesa (GL 4.6, Vulkan) | **None.** OpenGL 1.1 drawn in software |
| Sound | Audio service (WASAPI) | PipeWire (+ ALSA) | `audiod`, output only |
| Input | Raw Input, HID, gamepads | evdev / libinput, gamepads | `inputd`: keyboard, mouse, and game pads on USB (Xbox, PlayStation, HID; `gamepads.md`) |
| Filesystem | NTFS | ext4 / btrfs | RatFS for the system (names up to 123 characters); ext2 for data; FAT and ISO 9660 on USB sticks and discs |
| Installing apps | MSI / MSIX | deb / rpm / Flatpak | Signed `.lapp` packs (`pkg install`, `docs/manifest.md`) |
| Compiler on the system | none | usually none | **TinyCC** (`/bin/tcc`, `docs/tinycc.md`) and Lua 5.5 |
| Building for it elsewhere | the Windows SDK | the distribution's `-dev` packages | this devkit: `leptos-cc` with this machine's gcc, every library's headers, pkg-config files, a CMake toolchain file (`libraries.md`) |

## What replaces each Windows API

| Windows (fresh install) | Linux equivalent | LeptOS equivalent |
|---|---|---|
| **MFC** (not in the OS: `mfc140.dll` comes with the VC++ runtime), Win32 controls, WinForms (.NET 4.8 is built in) | GTK 3/4 (Qt on KDE) | **MGF** (`libmgf.so`, `docs/mgf.md`): LeptOS's own widgets, WinForms-like: C handles and callbacks, or Lua (`require "mgf"`). Layouts, buttons, fields, lists and list views, trees, combo boxes, tabs, splitters, menus, tool and status bars, modal dialogs, in the user's theme. Qt Designer `.ui` files load as live widgets with handlers by name (`on_save_clicked`), or as a dialog (`docs/form_dialog.md`). The system dialogs cover file, folder, message, input, colour and font |
| GDI, GDI+, Direct2D | Cairo, Skia | `gfx_fill`, `gfx_text`, `gfx_blit` (scaled, alpha-blended), and direct pixel access (`w.pixels` + `gfx_damage`). Lua adds `trapezoid`, `ellipse` and `clip`. No anti-aliased shapes or paths |
| DirectWrite | FreeType, HarfBuzz, Pango | Bitmap fonts (`.rfn`, `.rfn2`); TrueType fonts are converted to `.rfn2` with `gfx_bake_font`. Or FreeType 2.15 directly (`libfreetype.so`, `freetype2/`): outlines, hinting, colour glyphs; no HarfBuzz shaping |
| **DirectDraw** (still built in, emulated) | X11/Wayland shared memory, SDL surfaces | Write the window's pixel buffer directly, or use SDL 2 surfaces and its software renderer (`docs/sdl2.md`). Screen modes via `gfx_set_screen_mode` (the logged-in user or root). Fullscreen is a borderless window over the desktop |
| **Direct3D 9/11/12** (D3DX is not included) | OpenGL 4.6 / Vulkan on the GPU | **OpenGL 1.1 fixed-function in software** (`docs/opengl.md`): all of 1.1 plus GLU, through SDL (`SDL_WINDOW_OPENGL`) or `<GL/lept.h>`. No shaders, no GL 2.0 or later, no GL ES, no Vulkan. A clean Windows with only the basic display driver also falls back to software OpenGL 1.1 |
| DXGI (swap chain, vsync) | EGL / GLX | `SDL_GL_SwapWindow` with `SDL_GL_SetSwapInterval` (paces to 60/n frames a second), or `lglCopyToXRGB` + `gfx_show` |
| **XInput 1.4** (built in), DirectInput 8, GameInput | evdev, SDL GameController | **Game pads on USB** (`gamepads.md`): Xbox One/Series and Xbox 360 controllers, DualShock 4, DualSense, any HID pad or joystick, in one standard layout (XInput's buttons and axes), with both rumble motors. Through SDL's joystick and game controller API, Lua's `gfx.pads`, or `rat/pad.h` directly. Each user's dead zones, calibration and button layout are applied for every program. No wireless adapters, no Bluetooth, no trigger rumble. Keyboard (PC scancodes, typed characters in the user's layout) and a three-button mouse with a wheel. No pointer capture, no custom cursors |
| **XAudio2 2.9** (built in), WASAPI, DirectSound | PipeWire / PulseAudio, ALSA, SDL audio | `audio.h`: 16-bit sample streams at any rate, mono or stereo, mixed system-wide and listed in the volume mixer. Or SDL's audio callback, or Lua's `audio` module. **No recording, no 3D sound (X3DAudio), no effects**: mix and pan in your own code |
| Media Foundation, DirectShow | GStreamer, FFmpeg | **FFmpeg 9.1** libraries, dav1d for AV1, and `ffplay` as the Video Player (`docs/video.md`). No hardware decoding, and no `https://` in FFmpeg |
| Decoding sound files | GStreamer, libsndfile | `libaudiodec`: WAV, MP3, FLAC, Ogg Vorbis |
| WIC (images) | gdk-pixbuf, libpng, libjpeg | `libimage`: reads PNG, JPEG, GIF, BMP, TGA, PNM, WebP; writes PNG. Or libpng, libjpeg and libwebp directly |
| Winsock | BSD sockets | POSIX sockets (TCP, UDP), `getaddrinfo`, `poll` |
| WinHTTP / WinINet + Schannel | libcurl + OpenSSL / GnuTLS | libcurl 8.24 (HTTP, HTTPS, FTP), and `libtls.so`: LeptOS's TLS client and HTTP (`<lept/tls.h>`, `<lept/httpc.h>`) or a subset of OpenSSL 3's client API (`<openssl/ssl.h>`: no server side, no EVP), Mbed TLS underneath. The system's root certificates |
| CNG / BCrypt | OpenSSL libcrypto | Monocypher (Ed25519, X25519, ChaCha20, BLAKE2b, ...) |
| Registry | dconf / GSettings, `~/.config` | Plain files in `~/.config/<app>/`. `regd` only tracks installed packs |
| DLLs, `LoadLibrary`, COM | `.so`, `dlopen` | `dlopen` / `dlsym` and libffi. No COM-style component model |
| Win32 threads | pthreads | pthreads and semaphores (at most 64 threads, one CPU; `docs/threads.md`) |
| `CreateProcess` | `fork` / `exec` | `posix_spawn`, or `fork` / `exec` (copy-on-write) |
| Clipboard | X11 / Wayland selections | `clipd` (`<lept/clip.h>`): text up to 4 KB, lists of files, pictures and sounds up to 32 MB; one item, no choice of formats |
| Translations (MUI) | gettext | gettext (`libintl`, Lua `sys.gettext`) |
| Screenshots | GDI / Desktop Duplication | `gfx_screenshot` (the logged-in user only; `docs/screenshots.md`) |
| JSON / zip | WinRT JSON | cJSON, zlib, Lua `zip` |
| OpenCL, DirectCompute, CUDA | OpenCL via Mesa | None |
| Scripting (PowerShell) | Bash, Python | Lua 5.5 (`/bin/lua` with `gfx`, `sys`, `term`, `zip`, `audio`; `lua/lua_api.md`), also embeddable through `liblua` |

## Porting a DirectX or MFC program

- **Games:** move to **SDL 2** plus **OpenGL 1.1** fixed-function at a
  modest resolution, since everything is drawn on the CPU. That covers
  DirectDraw and Direct3D.
  - **Sound:** replace XAudio2 with SDL's audio callback or `audio.h`,
    and do 3D panning yourself.
  - **Input:** replace XInput with SDL's game controller API (the same
    buttons and axes) or `rat/pad.h`, and DirectInput with SDL's joystick
    API.
- **Tools and editors (MFC):** build the window from MGF's widgets
  (`docs/mgf.md`: menus, tool and status bars, lists, trees, tabs,
  dialogs; in C or Lua), and Qt Designer forms for settings.
  `templates/c-mgf` and `templates/lua-mgf` start such a program.
- **No LeptOS equivalent:** shaders, Vulkan and audio capture. A program
  that can't work without one of these can't be ported as it stands.

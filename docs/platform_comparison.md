# LeptOS, Linux and Windows compared

What a program can count on, on a freshly installed system: the layers
each system is built from, and what LeptOS offers in place of the Windows
APIs a program may be written for (MFC, XInput, XAudio2, DirectDraw,
Direct3D, ...).

The LeptOS column comes from this devkit, LeptOS 2027.1 (`include/`,
`lib/`, `docs/`, `lua/`). The Windows and Linux columns describe a clean
Windows 11 and a default Ubuntu 24.04 desktop, from general knowledge;
other Linux distributions differ in details.

In short: a fresh LeptOS covers the basics (windows, 2D drawing, a widget
toolkit, keyboard, mouse and game pads, sound output, image, audio and
video decoding, sockets, TLS and HTTP) and has a small gaming layer of its
own (time played, achievements, stats, saves, notifications). It has no
GPU 3D, no audio capture and no Bluetooth.

The closest stand-ins for Windows are:
- **MGF**, LeptOS's widget toolkit, for MFC and WinForms;
- **SDL 2** for DirectX-style programs, game controllers included;
- **OpenGL 1.1 in software** for Direct3D;
- **libgame** for Xbox-style achievements.

Every library in `/lib` has its headers in the devkit, with pkg-config
files and a CMake toolchain file ([libraries.md](libraries.md)).

## The layers

| Layer | Windows 11 | Linux desktop | LeptOS 2027.1 |
|---|---|---|---|
| Kernel | NT, many CPUs | Linux, many CPUs | Its own kernel; services such as mountd, inputd, audiod, notifyd and the display server run as separate programs. **One CPU**: threads take turns |
| Programs | PE, DLLs | ELF, `.so` | ELF, `.so` through `/lib/ld.so` |
| C library | UCRT | glibc | newlib plus LeptOS's POSIX layer. No `fork`, only `posix_spawn` |
| Windowing | win32k + DWM | X11 or Wayland | The display server: each window is a pixel buffer shared with it (`libgfx`) |
| Widget toolkit | Win32 controls, WinForms, WinUI | GTK (Qt on KDE) | **MGF** (`libmgf.so`), in C or Lua; the system's own apps (Files, the Markdown editor, form dialogs) use it ([mgf.md](mgf.md)) |
| GPU drivers | WDDM, D3D, Vulkan and GL from the vendor | Mesa (GL 4.6, Vulkan) | **None.** OpenGL 1.1 drawn in software |
| Sound | Audio service (WASAPI) | PipeWire (+ ALSA) | `audiod`, output only |
| Input | Raw Input, HID, gamepads, Bluetooth | evdev / libinput, gamepads, Bluetooth | `inputd`: keyboard, mouse, and game pads on USB (Xbox, PlayStation, HID; [gamepads.md](gamepads.md)). No Bluetooth |
| Notifications | Action Center toasts | the desktop's notifications (D-Bus) | `notifyd`: toasts in the bottom-right corner (`gfx_notify`, the `notify` command) |
| Filesystem | NTFS | ext4 / btrfs | RatFS for the system (names up to 123 characters); ext2 for data; FAT and ISO 9660 on USB sticks and discs, mounted at `/mnt/<label>` |
| Settings | the Settings app | GNOME Settings | **Settings**: Appearance, Display, Keyboard and Mouse, Game Controllers, Sound, Apps, System Update, and Network, Date and Time, Users and Disks as they come (Super+I) |
| Installing apps | MSI / MSIX, Microsoft Store | deb / rpm / Snap / Flatpak | Signed `.lapp` packs (`pkg install`, the App Manager in Settings; [manifest.md](manifest.md)) |
| Games | the Xbox app and Game Bar (Win+G) | Steam, if installed | The **Games app**, a couch view for pads, and a Super+G panel over the game ([games.md](games.md)) |
| Compiler on the system | none | usually none | **TinyCC** (`/bin/tcc`, and `libtcc` to compile C in memory; [tinycc.md](tinycc.md)) and Lua 5.5 |
| Building for it elsewhere | the Windows SDK | the distribution's `-dev` packages | This devkit: `leptos-cc` with this machine's gcc, every library's headers, pkg-config files, a CMake toolchain file ([libraries.md](libraries.md)); templates for consoles, windows, MGF, OpenGL and games |
| Running it elsewhere | Windows Sandbox, VMs | containers, VMs | The LeptOS simulator for Linux and Windows (`sim/`), for Lua apps ([simulator.md](simulator.md)); a VM for C programs |

## What replaces each Windows API

### Windows and drawing

| Windows (fresh install) | Linux equivalent | LeptOS equivalent |
|---|---|---|
| **MFC** (not in the OS: `mfc140.dll` comes with the VC++ runtime), Win32 controls, WinForms (.NET 4.8 is built in) | GTK 3/4 (Qt on KDE) | **MGF** (`libmgf.so`, [mgf.md](mgf.md)), close to WinForms: C handles and callbacks, or Lua (`require "mgf"`). It has layouts, buttons, fields, multi-line text, lists and list views, trees, combo boxes, tabs, splitters, menus, tool and status bars, timers and modal dialogs, drawn in the user's theme. Widgets of your own are classes, which can draw with libgfx. Qt Designer `.ui` files load as live widgets, with handlers connected by name (`on_save_clicked`), or as a dialog ([form_dialog.md](form_dialog.md)). The system dialogs cover file, folder, message, input, colour and font. No drag and drop, rich text or accessibility layer yet; one thread only |
| GDI, GDI+, Direct2D | Cairo, Skia | `gfx_fill`, `gfx_text`, `gfx_blit` (scaled, alpha-blended), and direct pixel access (`w.pixels` + `gfx_damage`). Lua adds `trapezoid`, `ellipse` and `clip`. No anti-aliased shapes or paths |
| DirectWrite | FreeType, HarfBuzz, Pango | Bitmap fonts (`.rfn`, `.rfn2`); TrueType fonts are converted to `.rfn2` with `gfx_bake_font`. Or FreeType 2.15 directly (`libfreetype.so`, `freetype2/`): outlines, hinting, colour glyphs. No HarfBuzz shaping |
| **DirectDraw** (still built in, emulated) | X11/Wayland shared memory, SDL surfaces | Write the window's pixel buffer directly, or use SDL 2 surfaces and its software renderer ([sdl2.md](sdl2.md)). Screen modes via `gfx_set_screen_mode` (the logged-in user or root). Fullscreen is a borderless window over the desktop |
| **Direct3D 9/11/12** (D3DX is not included) | OpenGL 4.6 / Vulkan on the GPU | **OpenGL 1.1 fixed-function in software** ([opengl.md](opengl.md)): all of 1.1 plus GLU, through SDL (`SDL_WINDOW_OPENGL`), `<GL/lept.h>`, or inside an MGF widget of your own. No shaders, no GL 2.0 or later, no GL ES, no Vulkan. A clean Windows with only the basic display driver also falls back to software OpenGL 1.1 |
| DXGI (swap chain, vsync) | EGL / GLX | `SDL_GL_SwapWindow` with `SDL_GL_SetSwapInterval` (paces to 60/n frames a second), or `lglCopyToXRGB` + `gfx_show` |
| Toast notifications (WinRT) | libnotify | `gfx_notify` / `gfx_notify_full` (icon, app name, title, text, how long), Lua `gfx.notify`, or the `notify` command. Up to four on screen; none over the lock screen |
| Screenshots | GDI / Desktop Duplication | `gfx_screenshot` (the logged-in user only; [screenshots.md](screenshots.md)) |

### Input, sound and games

| Windows (fresh install) | Linux equivalent | LeptOS equivalent |
|---|---|---|
| **XInput 1.4** (built in), DirectInput 8, GameInput | evdev, SDL GameController | **Game pads on USB** ([gamepads.md](gamepads.md)): Xbox One/Series and Xbox 360 controllers, DualShock 4, DualSense, Logitech F-series, and any HID pad or joystick. They come in one standard layout (XInput's buttons and axes), with both rumble motors. Use them through SDL's joystick and game controller API, Lua's `gfx.pads`, or `rat/pad.h` directly. Each user's dead zones, calibration and button layout (Settings > Game Controllers) apply in every program. No wireless adapters, no Bluetooth, no trigger rumble, no `SDL_Haptic` effects, and at most 4 pads at a time |
| Keyboard and mouse | evdev / libinput | PC scancodes and typed characters in the user's layout, and a three-button mouse with a wheel (`WIN_MOUSE_WHEEL`, `SDL_MOUSEWHEEL`). No pointer capture, no custom cursors |
| **XAudio2 2.9** (built in), WASAPI, DirectSound | PipeWire / PulseAudio, ALSA, SDL audio | `audio.h`: 16-bit sample streams at any rate, mono or stereo, mixed system-wide and listed in the volume mixer. Or SDL's audio callback, or Lua's `audio` module. **No recording, no 3D sound (X3DAudio), no effects**: mix and pan in your own code |
| **Xbox achievements** (GDK / Xbox services; they need an Xbox account), Game Bar (Win+G) | Steam's achievements, if Steam is installed | **libgame** (`<lgame.h>`, Lua `require "game"`; [porting-games.md](porting-games.md)). Achievements are declared in a JSON file in the pack and can be hidden, have progress towards a goal, or be translated. Unlocking one shows a toast. There are also stats with best scores, a save folder per player, and the time played, which `applaunch` records with no code in the game. The Games app, the couch view and Super+G show it all. Local only: no accounts, leaderboards or cloud saves |
| Game saves (Known Folder `Saved Games`) | `~/.local/share/<game>` | `lgame_save_dir()`: `~/.local/share/games/<name>/save/` |

### Media and files

| Windows (fresh install) | Linux equivalent | LeptOS equivalent |
|---|---|---|
| Media Foundation, DirectShow | GStreamer, FFmpeg | **FFmpeg 9.1** libraries, dav1d for AV1, and `ffplay` as the Video Player ([video.md](video.md)). No hardware decoding, and no `https://` in FFmpeg |
| Decoding sound files | GStreamer, libsndfile | `libaudiodec`: WAV, MP3, FLAC, Ogg Vorbis. Or libogg and libvorbis directly (encoding too) |
| WIC (images) | gdk-pixbuf, libpng, libjpeg | `libimage`: reads PNG, JPEG, GIF, BMP, TGA, PNM, WebP; writes PNG. Or libpng, libjpeg and libwebp directly |
| JSON, XML, zip | WinRT JSON, MSXML | cJSON, `<lept/xml.h>`, zlib, Lua `zip` |
| Removable drives, "Safely remove" | udisks, the file manager's Eject | Mounted when they come, at `/mnt/<label>`; Eject in Files or Settings > Disks |

### Network, security and the system

| Windows (fresh install) | Linux equivalent | LeptOS equivalent |
|---|---|---|
| Winsock | BSD sockets | POSIX sockets (TCP, UDP), `getaddrinfo`, `poll` |
| WinHTTP / WinINet + Schannel | libcurl + OpenSSL / GnuTLS | libcurl 8.24 (HTTP, HTTPS, FTP). Also `libtls.so`, which offers LeptOS's TLS client and HTTP (`<lept/tls.h>`, `<lept/httpc.h>`) or a subset of OpenSSL 3's client API (`<openssl/ssl.h>`: no server side, no EVP), with Mbed TLS underneath. Both use the system's root certificates |
| CNG / BCrypt | OpenSSL libcrypto | Monocypher (Ed25519, X25519, ChaCha20, BLAKE2b, ...) |
| Registry | dconf / GSettings, `~/.config` | Plain files in `~/.config/<app>/`. `regd` only tracks installed packs |
| DLLs, `LoadLibrary`, COM | `.so`, `dlopen` | `dlopen` / `dlsym` and libffi. No COM-style component model. Programs can't ship shared libraries of their own yet (`-shared` is refused) |
| Win32 threads | pthreads | pthreads, semaphores and C11 atomics (at most 64 threads, one CPU; [threads.md](threads.md)). No C11 `<threads.h>` |
| `CreateProcess` | `fork` / `exec` | `posix_spawn` |
| Clipboard | X11 / Wayland selections | `clipd`: text only, up to 255 bytes |
| Translations (MUI) | gettext | gettext (`libintl`, Lua `sys.gettext`) |
| OpenCL, DirectCompute, CUDA | OpenCL via Mesa | None |
| Scripting (PowerShell) | Bash, Python | Lua 5.5 (`/bin/lua` with `gfx`, `sys`, `term`, `zip`, `audio`, `mgf` and `game`; [lua_api.md](../lua/lua_api.md)), also embeddable through `liblua`. `/bin/lua` can't load C modules |

## Porting a DirectX or MFC program

- **Games:** move to **SDL 2** plus **OpenGL 1.1** fixed-function at a
  modest resolution, since everything is drawn on the CPU. That covers
  DirectDraw and Direct3D. A game that is already on SDL 2 usually builds
  as it is, with `leptos-cc` or CMake ([porting-games.md](porting-games.md)).
  - **Sound:** replace XAudio2 with SDL's audio callback or `audio.h`,
    and do 3D panning yourself.
  - **Input:** replace XInput with SDL's game controller API (the same
    buttons and axes) or `rat/pad.h`, and DirectInput with SDL's joystick
    API.
  - **Achievements:** replace Xbox or Steam achievements with libgame's
    `lgame_unlock` and `lgame_progress`, and mark the pack `"game": true`.
    Saves go in `lgame_save_dir()`, because the pack is read-only.
  - `templates/c-game` and `templates/lua-game` are starting points.
- **Tools and editors (MFC):** build the window from MGF's widgets
  ([mgf.md](mgf.md): menus, tool and status bars, lists, trees, tabs,
  dialogs; in C or Lua). Use Qt Designer forms for settings. A view that
  MGF has no widget for, such as a 3D view, becomes a widget class of your
  own. `templates/c-mgf` and `templates/lua-mgf` are starting points, and
  `examples/meshview` puts an OpenGL view in an MGF window.
- **No LeptOS equivalent:** shaders, Vulkan, audio capture, Bluetooth,
  online services (accounts, leaderboards, cloud saves) and more than one
  CPU core. A program that can't work without one of these can't be
  ported as it stands.

## What changed since the first comparison

The first version of this document was written against the devkit before
its 2026-12-20 update. Since then:

- **Widget toolkit:** "None" became MGF, with its Lua module and Qt
  Designer forms as live widgets.
- **Game pads:** "None" became USB pads through `inputd`, in SDL, Lua and
  `rat/pad.h`, with per-user settings.
- **Gaming layer (new):** libgame, the Games app, the couch view, Super+G,
  and `"game"` and `"achievements"` in the manifest.
- **Notifications (new):** `notifyd`, `gfx_notify` and `notify`.
- **Headers:** libcurl, libtls (with the OpenSSL subset), libpng,
  libjpeg, FreeType, Ogg and Vorbis, and libtcc now have their headers, so
  every library in `/lib` can be used from C. pkg-config files and a CMake
  toolchain file came with them.
- **Settings:** the separate settings programs became one Settings
  window. Sticks and discs are mounted and ejected from the desktop.

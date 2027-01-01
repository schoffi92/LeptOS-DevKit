# Libraries, pkg-config and CMake

Every shared library of LeptOS's `/lib` is in `lib/`, with its headers in
`include/`, so a C program can use any of them. `leptos-cc` links them
"as needed": name them with `-l` or not, a program records only the ones
it calls. Each also has a pkg-config file under its Linux name, and
`cmake/leptos.cmake` builds CMake projects, so most libraries' and
programs' own build files work unchanged.

## The libraries

| Library | Headers | pkg-config | About it |
|---|---|---|---|
| `libc.so` | the C library (newlib), POSIX (`leptos/`, searched first), `rat/` (the system's messages and services), and `<lept/fs.h>`, `pty_client.h`, `userdir.h`, `tz.h`, `netconf.h`, `rootrun.h`, `keepfile.h` (to save a file so that the old one is there until the new one is complete) | none: always linked | `c-apps.md`, `threads.md`, `virtual-machines.md` (`<hvm.h>`) |
| `libgfx.so` | `gfx.h`, `image.h`, `audio.h`, `audiodec.h`; `<lept/utf8.h>`, `uitheme.h`, `uifont.h`, `theme.h`, `textfield.h`, `ttf.h`, `xml.h`, `uiform.h`, `termline.h`, `inputcfg.h`, `padcfg.h`, `displaycfg.h` | `leptos-gfx` | `gfx_api.md` |
| `libmgf.so` | `mgf.h` | `leptos-mgf` | `mgf.md`: widgets, layouts, menus, dialogs, Qt Designer forms |
| `libgame.so` | `lgame.h` | `leptos-game` | `porting-games.md`: achievements, stats, saves, time played |
| `libsound.so` | `lsound.h` | `leptos-sound` | `sound.md`: sound cards, effects and recorders in software |
| `libimage.so` | `image.h` | `leptos-image` | `gfx_api.md` |
| `liblept2d.so`, `libtextlayout.so`, `libpdfout.so` | `lept2d.h`, `textlayout.h`, `pdfout.h` | `leptos-lept2d`, `leptos-textlayout`, `leptos-pdfout` | `lept2d.md`: vector drawing; paragraphs set into lines; writing PDF files |
| `liboffice.so` | `doc.h`, `officefile.h` | `leptos-office` | `office.md`: DOCX and ODT documents set into pages; the archives and XML inside office files |
| `libsheet.so` | `sheet.h` | `leptos-sheet` | `sheet.md`: spreadsheets without a window: cells, formulas, formats, undo, charts, XLSX, ODS and CSV files |
| `libmail.so` | `mail.h` | `leptos-mail` | `mail.md`: electronic mail: messages read and written, IMAP, SMTP, a folder's copy on this computer |
| `libpim.so` | `pim.h` | `leptos-pim` | `pim.md`: calendars and contacts: iCalendar and vCard, events that repeat, a copy on this computer, CalDAV and CardDAV |
| `libprint.so` | `print.h` | `leptos-print` | `printing.md`: printing: printers found and asked, pages drawn with `lept2d.h`, the print dialog |
| `libaudiodec.so` | `audiodec.h` | `leptos-audiodec` | `gfx_api.md` |
| `libintl.so` | `libintl.h` | `leptos-intl` | gettext's API |
| `libtls.so` | `<lept/tls.h>`, `<lept/httpc.h>` (LeptOS's TLS client and HTTP), `openssl/` (a subset of OpenSSL 3's client API, over Mbed TLS) | `leptos-tls`, `openssl`, `libssl`, `libcrypto` | the headers; the subset's limits are at the top of `openssl/ssl.h` |
| `libcurl.so` | `curl/curl.h` | `libcurl` | curl 8.24.0: HTTP, HTTPS, FTP, files; its certificates are the system's |
| `libz.so` | `zlib.h` | `zlib` | zlib 1.4 |
| `libpng.so` | `png.h` (with its `pnglibconf.h`) | `libpng`, `libpng16` | libpng 1.6.59 |
| `libjpeg.so` | `jpeglib.h` (after `<stdio.h>`, as IJG's documents say) | `libjpeg` | IJG libjpeg 9f |
| `libwebp.so`, `libwebpdemux.so`, `libwebpmux.so`, `libsharpyuv.so` | `webp/`; `webp/sharpyuv/`, included as `<sharpyuv/sharpyuv.h>` with `-I include/webp` (the `.pc` adds it) | `libwebp`, `libwebpdemux`, `libwebpmux`, `libsharpyuv` | libwebp 1.6.0 |
| `libfreetype.so` | `freetype2/` (`-I include/freetype2`, from the `.pc`): `<ft2build.h>`, then `FT_FREETYPE_H` | `freetype2` | FreeType 2.15.0. The devkit's `ft2build.h` brings in LeptOS's build options (`leptos_ftoption.h`): zlib, PNG colour glyphs, no bzip2, Brotli or HarfBuzz |
| `libogg.so`, `libvorbis.so`, `libvorbisfile.so`, `libvorbisenc.so` | `ogg/`, `vorbis/` | `ogg`, `vorbis`, `vorbisfile`, `vorbisenc` | libogg 1.3.6, libvorbis 1.3.7 |
| `libSDL2.so` | `SDL2/` (`#include <SDL.h>` or `<SDL2/SDL.h>`) | `sdl2` | `sdl2.md` |
| `libGL.so`, `libGLU.so` | `GL/gl.h`, `GL/glu.h`, `GL/lept.h` | `gl`, `glu` | `opengl.md` |
| `libavcodec.so` ... `libavdevice.so`, `libdav1d.so` | `libavcodec/` ... `libavdevice/`, `dav1d/` | `libavutil`, `libswresample`, `libswscale`, `libavcodec`, `libavformat`, `libavfilter`, `libavdevice`, `dav1d` | `video.md` |
| `libcjson.so` | `cJSON.h` | `libcjson` | cJSON 1.7.19 |
| `libexpat.so` | `expat.h` | `expat` | expat 2.11.0: reading XML |
| `liblua.so` | `lua.h`, `lauxlib.h`, `lualib.h` | `lua`, `lua5.5` | Lua 5.5.1 |
| `libffi.so` | `ffi.h` | `libffi` | libffi 3.8.3 |
| `libmonocypher.so` | `monocypher.h`, `monocypher-ed25519.h` | `monocypher` | Monocypher 4.0.3 |
| `libtcc.so` | `libtcc.h` | `libtcc` | TinyCC as a library: compile C in memory (`tinycc.md`) |

From C++, include Lua's and FFmpeg's headers inside `extern "C" { }`, as those
projects want it; all others do that themselves.

LeptOS's own headers are in `lept/` because their names (`utf8.h`,
`tls.h`, `fs.h`, `theme.h`) are common in other projects; the older five
(`gfx.h`, `image.h`, `audio.h`, `audiodec.h`, `libintl.h`) stay at the
top. A few headers are deliberately absent: C11 `<threads.h>` (use
pthreads), and other systems' headers from newlib (`utmp.h`). FFmpeg's
headers for other systems' video hardware (Direct3D, VA-API, CUDA, ...)
are there, as FFmpeg installs them, but need what LeptOS does not have.

## pkg-config

The `.pc` files are in `lib/pkgconfig`. They find the devkit from where
they are, so it works wherever it is unpacked:

    export PKG_CONFIG_LIBDIR=$HOME/leptos-devkit/lib/pkgconfig
    leptos-cc $(pkg-config --cflags freetype2 libcurl) -o fetch fetch.c \
        $(pkg-config --libs freetype2 libcurl)

Set `PKG_CONFIG_LIBDIR`, not `PKG_CONFIG_PATH`, so that this machine's own
`.pc` files are not found too. Programs whose configure scripts run
`pkg-config` find LeptOS's libraries this way, with `CC=leptos-cc`.

## CMake

`cmake/leptos.cmake` is a toolchain file: the compiler is `leptos-cc`,
and `find_package(PkgConfig)`, `find_path` and `find_library` look only in
the devkit.

    cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$HOME/leptos-devkit/cmake/leptos.cmake
    cmake --build build

A `CMakeLists.txt` can tell it is building for LeptOS by `LEPTOS`:

```cmake
cmake_minimum_required(VERSION 3.13)
project(viewer C)
find_package(PkgConfig REQUIRED)
pkg_check_modules(DEPS REQUIRED IMPORTED_TARGET sdl2 freetype2)
add_executable(viewer main.c)
target_link_libraries(viewer PkgConfig::DEPS)
```

CMake's own `find_package(SDL2)`, `find_package(ZLIB)` and the like may
work too, but pkg-config is what the devkit is checked with. Put the
program into a pack as usual (`c-apps.md`).

`leptos-cc -shared` makes a shared object of your own, compiled with
`-fPIC` (give `-fPIC` yourself to objects made with `-c` first) and named
by its file (`-o lib/libgreet.so`: the soname `libgreet.so`;
`-Wl,-soname,x` chooses another). It is either a Lua C module, which Lua
`dlopen`s by its path (`lua/lua_api.md`, "C modules"), or a library of
your pack's own.

## A pack's own libraries

A program may need a library that is not one of LeptOS's: put it in the
pack's `lib/` folder. `lapp-new c-libapp <name>` starts such an app:

```
libsrc/greet.c   ->  lib/libmyapp.so     leptos-cc -shared -o libmyapp.so libsrc/*.c
main.c           ->  bin/myapp           leptos-cc -Ilibsrc -o myapp main.c libmyapp.so
```

When a program names a library of your own (a `.so` file, `-L`, or an
`-l` that is not LeptOS's), `leptos-cc` gives it the RUNPATH
`$ORIGIN/../lib`: "the `lib/` beside my `bin/`". A shared object that
names one gets `$ORIGIN`: its own folder. `-Wl,-rpath,...` replaces
either. On LeptOS, `ld.so` looks there before `/lib`, and only inside the
program's own pack (`/apps/<name>/`), which `pkg` installed read-only. A
RUNPATH that leads out of the pack is not looked in, and a program that
is not in a pack (one you copied to your home folder) finds only
`/lib`'s libraries. `dlopen("libgreet.so")`, by its bare name, looks the
same way.

A library several apps share goes in a library pack instead
(`"type": "library"`): `pkg install` puts it in `/lib`, and each app lists
it in its manifest's `needs` (`docs/manifest.md`, "Library packs").

List the library in the manifest's `files` (mode `"0644"`). `mkpack`
checks that every library each program and library in the pack needs is
either LeptOS's or in the pack where its RUNPATH points; one that is
neither is a warning, an error with `--strict` (the template packs with
`--strict`).

## What leptos-cc takes

gcc's options, as build systems give them: `-c`, `-o`, `-E`, `-S`, `-D`,
`-I`, `-W...`, `-std=`, `-MD`/`-MT`/`-MF` (dependency files), `-Wl,...`,
`-Xlinker` and `-rdynamic` (to the linker), `.o` and `.a` files, a
library's `.so` by its path, `-l` and `-L`. `-lm`, `-lpthread`, `-ldl`,
`-lrt`, `-pthread` and `-lSDL2main` are accepted and change nothing
(`libc.so` has them all). `CC` chooses the compiler under it (gcc if not
set, or if set to `leptos-cc` itself).

## How it is checked

The build machine's `make devkit-check` compiles every header on its own,
links a program with a function from every library (and checks it needs
them all), resolves every `.pc` file, and builds a CMake project with the
toolchain file, besides building each template.

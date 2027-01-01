# C apps

A C app for LeptOS is a POSIX program, linked against LeptOS's shared
libraries in `/lib`. The devkit builds it with your machine's own gcc:
`bin/leptos-cc` hands gcc LeptOS's headers instead of the machine's, and
links with LeptOS's start code and libraries.

    leptos-cc -O2 -Wall -o hello hello.c
    leptos-cc -O2 -o paint main.c draw.c         # several files
    leptos-cc -c draw.c                          # an object file only

The result runs on LeptOS, not on your machine (its interpreter is
`/lib/ld.so`). Every LeptOS library is linked "as needed": the program
records only the ones it uses, so `-lgfx` and the like are not needed
(but do no harm). Your own libraries and objects are linked as with gcc
(`-L`, `-l`, `.a`, `.o`).

`leptos-cc` uses `gcc` and `ld` from your `PATH`; `CC=clang` and `LD=` choose
others. LeptOS itself has a `leptos-cc` with the same options, on TinyCC
(`tinycc.md`): C99 and C11, no `_Complex` or SSE intrinsics.

## What a program can use

- The C library and POSIX: stdio, files and directories, `time`, sockets
  (TCP and UDP, `getaddrinfo`), `poll`, `posix_spawn`, terminals, `mmap`,
  `dlopen`, `fork` and the `exec` family (all of POSIX.1-1990:
  `docs/posix.md`). `posix_spawn` is the lighter way to start a program;
  in the simulator it is the only one (`fork` and `exec` say `ENOSYS`).
- LeptOS's libraries: windows and drawing (`gfx.h`), images (`image.h`),
  sound (`audio.h`, `audiodec.h`), translations (`libintl.h`), and the
  rest of their API in `<lept/...>`: UTF-8 (`lept/utf8.h`), the user's
  theme and font (`lept/uitheme.h`, `lept/uifont.h`), a text field
  (`lept/textfield.h`), XML and Qt Designer forms, game pad settings,
  TLS and HTTP (`lept/tls.h`, `lept/httpc.h`; or the OpenSSL subset in
  `<openssl/ssl.h>`) (`docs/gfx_api.md`, `docs/libraries.md`).
- The other libraries in `/lib`, each with its headers: SDL 2, OpenGL 1.1,
  libcurl, zlib, libpng, libjpeg, libwebp, FreeType, Ogg and Vorbis,
  FFmpeg and dav1d, cJSON, Lua, libffi, Monocypher, libtcc
  (`docs/libraries.md`).
- Threads: pthreads, semaphores, C11 atomics (`docs/threads.md`). Not
  C11's `<threads.h>`.

## Things to know

- **The stack is 16 KiB** unless the program asks for more:
  `const size_t posix_stack_size = 256 * 1024;` at file level. Keep big
  arrays static or on the heap.
- **No environment from the desktop.** A program started from the desktop
  or by `applaunch` gets no environment variables (`HOME` included); find
  your files through the arguments (`"args": ["${pack}/share/myapp"]` in
  the manifest) and the user's home with `getpwuid(getuid())`.
- **The pack is read-only.** Write settings and documents under the
  user's home, e.g. `~/.config/<app>/`.
- **`__LeptOS__`** is defined when compiling for LeptOS (with `leptos-cc`
  and with `tcc`), if your code needs to tell.

## The program in a pack

The template's `make lapp` strips the program and packs it as `bin/<name>`:

    mkpack <name>.lapp manifest.json bin/<name>=<name>.stripped share/<name>/logo.png=logo.png

with `"type": "native-app"` and `"entry": { "exec": "bin/<name>" }` in the
manifest; add each extra file to `"files"` as well (`docs/manifest.md`).
A console program gets `"terminal": true`, so it opens in a Terminal
window.

## Translations

A program's text can follow the user's language (Appearance), as
LeptOS's own does. `<libintl.h>` is GNU gettext's interface, in
`/lib/libintl.so`: keep the text English in the source, marked, and look
it up where it is shown:

    #include <libintl.h>
    #define _(s) gettext(s)

    bindtextdomain("myapp", "/apps/myapp/locale");   /* the pack's translations */
    textdomain("myapp");
    gfx_text(w, x, y, _("Click me"), color, s);
    snprintf(t, sizeof t, ngettext("%d file", "%d files", n), n);

The c-window template does this. On the build machine (GNU gettext's
tools: `msgfmt`, `xgettext`, `msginit`, `msgmerge`):

    make pot                                     # locale/myapp.pot: every marked string
    msginit -l de -i locale/myapp.pot -o locale/de.po
    # translate de.po (a text file; Poedit and other .po editors work too)
    make lapp                                    # compiles locale/*.po into the pack

`make pot` again after changing the text merges the new strings into each
`.po`; changed ones come back marked `fuzzy`, and stay English until
checked. Text without a translation shows in English.

## On LeptOS itself

`/bin/tcc` compiles the same programs on LeptOS, with the same headers:

    tcc -o hello hello.c -lgfx
    tcc -run -lgfx hello.c

There `-l` is needed for each library. `mkpack` is there too (`/bin/mkpack`),
and a `leptos-cc` on TinyCC, so a pack can be made on LeptOS as well. See
`docs/tinycc.md`.

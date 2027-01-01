# Shared libraries

LeptOS runs dynamically linked ELF programs: the program file holds only
its own code, and the C library and others are shared libraries (`.so`
files in `/lib`) that a dynamic loader, `ld.so`, puts beside it when it
starts.

This document has two parts:

1. **How it works**: the design, the start-up sequence, the files.
2. **Co-op version: your pieces**: the phase was written by Claude alone,
   at the user's request. Had it been co-op programming (as Minimise and
   Maximise were), each step would have handed the user one focused piece.
   That part lists them: where, what it must do, how you know it is done,
   and what tends to go wrong. Any of them can be redone as an exercise:
   delete the body, write it again, run the test.

Status: **complete** (5 steps, then more libraries). The kernel half and
the loader work; forty-eight libraries are shared (`libc.so`, `libgfx.so`,
`libtls.so`, `libcurl.so`, `libz.so`, `libpng.so`, `libjpeg.so`,
`libcjson.so`, `libexpat.so`, `liblua.so`, `libfreetype.so`,
`liblept2d.so`, `libtextlayout.so`, `libpdfout.so`, `liboffice.so`, `libsheet.so`, `libmail.so`, `libpim.so`,
`libprint.so`, `libogg.so`,
`libvorbis.so`, `libvorbisfile.so`, `libvorbisenc.so`, `libaudiodec.so`,
`libsharpyuv.so`, `libwebp.so`, `libwebpdemux.so`, `libwebpmux.so`,
`libimage.so`, `libtcc.so`, `libffi.so`, `libmonocypher.so`, `libSDL2.so`,
`libintl.so`, `libmgf.so`, `libgame.so`, `libdaemon.so`, `libsound.so`,
`libGL.so`, `libGLU.so`, FFmpeg's seven and `libdav1d.so`);
programs can load more while they run (`dlopen`); and every POSIX app is dynamically linked against them. Native programs (the
services and drivers in `src/user/programs/`) stay static. What was left
out on purpose is under "Not done" at the end of Part 1.

---

## Part 1: how it works

### Why

Every POSIX app carried its own copy of newlib, the POSIX layer and, for
the GUI apps, the graphics library: the same code dozens of times on the
drive. With shared libraries it is on the drive once, and a fix to it
reaches every program without relinking them.

### The address map of a process

| Address                 | What                                              |
|-------------------------|---------------------------------------------------|
| `0x400000`              | the program (code, read-only data, data)          |
| `0x100000000000` 16 TiB | the heap (sbrk, malloc)                           |
| `0x200000000000` 32 TiB | mmap(0, ...): shared libraries go here            |
| `0x7F0000000000`        | `ld.so`, the dynamic loader                       |
| `0x7FFFFFFFF000`        | the top of the stack (it grows down, up to 8 MiB) |

### Who loads what

The kernel reads no files: the filesystem is a user-space server. So:

- the **spawner** (`posix_spawn`, applaunch, launch...) reads the program
  file, as before, and hands its bytes to the spawn system call;
- the **kernel** maps the program's segments. If the program names an
  interpreter (`PT_INTERP`, which must be `/lib/ld.so`), the kernel also
  maps `ld.so`, which it takes from the **boot module `ldso`**: GRUB
  loaded it with the kernel, so no file needs reading;
- **`ld.so`** starts first, and loads the libraries the program needs
  (it is a user program: it may read files);
- then it jumps to the program's own entry point.

Nothing changes for the spawners: a dynamically linked program is spawned
like any other.

### How ld.so starts

The kernel starts every program with six registers set, the first six
arguments of a C function (`src/kernel/asm/usermode.asm`):

| Register | Static program        | Dynamic program (ld.so runs) |
|----------|-----------------------|------------------------------|
| `rdi`    | arg0 (argc)           | the program's arg0           |
| `rsi`    | arg1 (argv)           | the program's arg1           |
| `rdx`    | 0                     | the program's entry point    |
| `rcx`    | 0                     | the program's `_DYNAMIC`     |
| `r8`     | 0                     | the program's ELF program headers |
| `r9`     | 0                     | how many there are           |

So `ld.so`'s main is `main(arg0, arg1, prog_entry, prog_dynamic,
prog_phdr, prog_phnum)` (the headers tell it the program's thread-locals,
and whether `RAT_EXE`, below, is true), and when it is done it starts the program with `ldso_jump(prog_entry, arg0,
arg1, &api)` (`src/user/ldso/jump.asm`): rdi/rsi as the kernel would have
set them, rdx a pointer to `ld.so`'s services (for `dlopen`, below), rcx
cleared, on a 16-byte aligned stack. A static program finds 0 in rdx.

### What ld.so does

`src/user/ldso/ldso.c`, in order:

1. **Find the libraries.** The program's dynamic table lists the
   libraries it needs (`DT_NEEDED`). Each is read from `/lib/<name>`
   (or from the program's own pack: "A pack's own libraries" below; or,
   if `/lib` has none of that name, from `/usr/local/lib`), and
   the libraries *they* need in turn: breadth first, each library once.
2. **Place each library.** A library's code is position-independent, so
   it can go anywhere: one `mmap` region holds all its segments (their
   distances stay as the linker made them), the file's bytes are copied
   in, and the rest stays zero (`.bss`). Its "base" is where its address
   0 ended up.
3. **Relocate.** Every address that depends on where things went is
   written now, from the relocation tables (`DT_RELA` and `DT_JMPREL`).
   `-z now`: everything is bound at load time; there is no lazy binding.
   The libraries are relocated first, the program last.
4. **Protect.** Each library segment gets its final permissions: code
   read+execute, constants read-only, data read+write, and the RELRO part
   (the GOT, pointer tables written only by relocation) read-only. The
   program's own RELRO stays writable for now ("Not done", below).
5. **Construct.** The libraries' constructors (`DT_INIT_ARRAY`) run, the
   most deeply needed library first. The program's own constructors are
   its start code's job.
6. **Start the program**, as the kernel would have.

Any failure prints `ld.so: <program>: <what>`, e.g.
`ld.so: /apps/tests/bin/dynmissing: cannot open /lib/libdynmissing.so`,
and the program exits with **127** (as a shell reports "command not
found").

#### A pack's own libraries

A program in a pack may carry libraries that are not the system's, in
the pack's `lib/` folder. The program (or a library) says where in its
**`DT_RUNPATH`** (or the older `DT_RPATH`), as on Linux: a folder list,
where **`$ORIGIN`** is the folder the file itself is in. `leptos-cc`
writes `$ORIGIN/../lib` for a program that names a library of its own,
so `/apps/<name>/bin/x` looks in `/apps/<name>/lib`. For each library a
file needs, `ld.so` tries that file's `$ORIGIN` folders first, then
`/lib`, then `/usr/local/lib`.

Only `$ORIGIN` folders are used, and only when the folder, made plain
(no `.` or `..` left), is **inside the program's own pack**,
`/apps/<name>/`. A pack is read-only and installed by `pkg`, as `/lib` is
root's: nothing a user can write is ever searched, and a RUNPATH that
climbs out of the pack (`$ORIGIN/../../other/lib`) is not looked in. A
program outside `/apps` gets no `$ORIGIN` at all.

`ld.so` learns the program's path from whoever started it: `posix_spawn`,
`applaunch` and `init` put **`RAT_EXE=<path>`** in the new process's
environment (one of the POSIX layer's startup variables: children never
inherit it, and the program does not see it). `ld.so` believes it only if
that file's program headers are the very ones the kernel loaded (the
kernel tells it where they are); otherwise the program simply gets no
`$ORIGIN`, as a program outside a pack.

`dlopen("libx.so")`, a bare name, looks the same way, through the
program's RUNPATH, then `/lib` and `/usr/local/lib`.

`mkpack` checks a pack the same way: every `DT_NEEDED` of every ELF file
in it must be a system library (`mk/libversions.mk`'s sonames, or their
plain names) or found in the pack through the file's `$ORIGIN` folders.
One that is neither is a warning, an error with `--strict`;
`--needs-ok=<name>` accepts one on purpose (the tests pack has two:
`dynmissing`'s library, missing on purpose, and `privescape`'s).

#### Library packs

A library others share goes into `/lib` itself, by a **library pack**
(`"type": "library"`, `manifest.md`, "Library packs"): `pkg install`
copies its `lib/` files there with their soname links, records them as
the pack's own, never replaces a system library or another pack's, and
keeps every app's `needs` met (install refuses an app whose library is
missing, remove a library an app needs). For `ld.so` they are then
libraries like the system's.

#### Symbols

A symbol is looked up in the **program first, then the libraries in load
order**: the first definition wins. A library's own references to its
global symbols also go through this lookup (through its GOT), so if the
program defines the same name, the library uses the program's. This is
how copy relocations work (below).

The lookup uses each file's **System V hash table** (`DT_HASH`, linked
with `--hash-style=sysv`): `buckets[hash % nbucket]` starts a chain of
symbol indices, followed through `chains[]` until 0.

#### Relocation types

| Type          | Writes                  | Used for                                                  |
|---------------|-------------------------|-----------------------------------------------------------|
| `RELATIVE`    | base + addend           | a pointer to something in the same file                   |
| `64`          | symbol + addend         | a pointer to a symbol in data                             |
| `GLOB_DAT`    | symbol                  | a GOT entry: code reaching a global through the GOT       |
| `JUMP_SLOT`   | symbol                  | a PLT's GOT entry: a call to a function in another file   |
| `COPY`        | the symbol's bytes      | the program's own copy of a library variable              |
| `DTPMOD64`, `DTPOFF64`, `TPOFF64` | the thread-local's library, its offset in the library's block, or from the thread pointer | thread-local variables (`docs/threads.md`) |

**Why COPY:** the program is ordinary (non-PIC) code: it reaches a
variable at a fixed address, so the variable must live in the program.
The linker reserves room for it in the program's `.bss`, and the loader
copies the library's initial value there. From then on everyone, the
library included, uses the program's copy. (That is also why libraries
are relocated before the program: the value copied must already be
relocated.)

**One function, one address:** when the program takes the *address* of a
library function, the linker gives it the program's PLT entry as the
function's address (the program's symbol is undefined but has a value:
the "canonical address"). Pointers to the function must all be that
address, or `f == g` would fail between the program and a library. But a
*call* through the program's PLT must not resolve to the PLT entry
itself, or it would call itself forever. So the lookup counts such a
symbol for pointers (`GLOB_DAT`, `64`) and skips it for calls
(`JUMP_SLOT`).

### mprotect and W^X

A library's code must be copied into memory and fixed up (the addresses
in it depend on where it was put), and only then run. mmap gives
read/write pages that never execute; **`SYS_MPROTECT`** (33) changes a
page's permissions afterwards:

    sys_mprotect(address, length, RAT_PROT_READ | RAT_PROT_EXEC)

- **W^X**: never writable and executable at once (`RAT_EPERM`). A bug
  that lets an attacker write into a program's memory cannot plant code
  and run it.
- Only the caller's **own** pages: not shared memory (its rights come
  from its owner's grant) and not memory granted to drivers.
- All or nothing: every page is checked before any is changed.
- The kernel flushes each changed page from the TLB (`invlpg`): the CPU
  caches page permissions, and would otherwise keep using the old ones.

`mprotecttest` checks all of this at boot, including two children that
must be killed: one writes to a page made read-only, one runs a page that
is not executable.

POSIX apps have it as `mprotect()` (`<sys/mman.h>`, `posix/posix.c`): asking
for `PROT_WRITE | PROT_EXEC` is `EACCES`. `tcc -run` is its user
(`docs/tinycc.md`).

### dlopen

`ld.so` stays mapped while the program runs, with its list of loaded
objects. `dlopen`, `dlsym`, `dlerror` and `dlclose` (`<dlfcn.h>`,
`posix/dlfcn.c`) call back into it: it hands the program a small table
of functions (`struct ldso_api`, `src/user/lib/ldso_api.h`: three for
`dlopen`, two for a new thread's thread-locals) in rdx;
`crt0_dyn` passes it to `posix_start_dyn` as a seventh argument, and libc
keeps it.

- **`dlopen(name)`**: a name without a slash is looked for in the
  program's `$ORIGIN` RUNPATH folders inside its pack, then `/lib`, then
  `/usr/local/lib`; one with a slash is opened as it is (the program asks for it itself: it
  could as well read the code in by hand), a relative one from the
  current folder, which `libc.so` puts before it. Then `ld.so` does what it does
  at start, for the new objects only: loads what the library needs,
  relocates, protects, runs the constructors. A library already loaded,
  by its name, its soname or its file, is not loaded twice: `dlopen("/lib/libz.so")`
  in a program that already has `libz.so.1` gives that one (`ld.so` reads
  `DT_SONAME` and names each object by it). `dlopen(NULL)` is the program.
- **`dlsym(handle, name)`**: `RTLD_DEFAULT` (or the program's handle)
  searches everything, the program first; a library's handle searches
  that library and the ones it needs.
- **Errors.** At start, anything wrong ends the program (127). During
  `dlopen` it must not: `fail()` throws back to `dlopen` instead
  (`ldso_catch`/`ldso_throw`, a setjmp/longjmp pair of a dozen
  instructions in `jump.asm`), which forgets the objects it had added and
  returns NULL; `dlerror` gives the reason ("cannot open
  /lib/libnosuch.so", "undefined symbol ...").
- **Not done**: `dlclose` unloads nothing; `RTLD_LAZY` binds at once like
  `RTLD_NOW`; every library's symbols are visible to later ones
  (`RTLD_LOCAL` works as `RTLD_GLOBAL`); `dladdr` and `dlinfo` are absent.
  `ld.so` holds at most 64 objects.
- **Thread-locals.** A library with `__thread` variables can be
  `dlopen`ed: its block is added to every thread that already exists, from
  room each thread keeps for it (`docs/threads.md`, section 2). SDL loads
  `libGL.so.1` this way.

`tcc -run` is the first user: TinyCC resolves a program's calls into libc
with `dlsym(RTLD_DEFAULT, ...)` and loads `-lgfx` with `dlopen`.

### Building

- **`ld.so`** (`src/user/ldso/`) is a native program linked at
  `0x7F0000000000` (a copy of `user.ld` with that address,
  `$(BUILD_DIR)/ldso.ld`). Its objects, and the copies of `lib/` it links,
  are **position-independent**: ordinary code reaches its data through
  32-bit absolute addresses, which cannot point that high.
- A **shared library**: objects built with `-fPIC` (into
  `$(BUILD_DIR)/pic/`), linked with `ld -shared --hash-style=sysv -z now`.
- A **dynamically linked program**: linked with ld's own linker script
  (`DYN_LDFLAGS` in `src/user/Makefile`), which lays out the interpreter
  path, the dynamic table, the GOT and the PLT. GNU ld only makes a
  program dynamic when it is linked against at least one shared library.
- Libraries go in **`/lib`** on the drive (`DRIVE_LIBS` in `mk/drive.mk`),
  stripped.

Check a file with `readelf -l` (look for `INTERP` and `DYNAMIC`) and
`readelf -d` (`NEEDED` lists the libraries it wants).

### The shared libraries

The libraries POSIX apps share (`src/user/mk/sharedlibs.mk`):

| Library      | Holds | Needs |
|--------------|-------|-------|
| `libc.so`    | newlib (the C library and libm), the POSIX layer (`posix/`), the filesystem and pty clients, `lib/userdir.c` (`LIBC_SRC`) | nothing |
| `libgfx.so`  | windows, fonts, themes, forms, sound, text fields (`LIBGFX_SRC`) | `libc.so` |
| `libmgf.so`  | ours (`lib/mgf`): MGF, the widget toolkit (`mgf.h`; `docs/mgf.md`) | `libimage.so`, `libgfx.so`, `libintl.so` |
| `libgame.so` | ours (`lib/game`): achievements, stats and saves (`lgame.h`; `docs/porting-games.md`) | `libcjson.so`, `libgfx.so`, `libintl.so` |
| `libdaemon.so` | ours (`lib/daemon`): a daemon's loop and events (`ldaemon.h`; `docs/daemons.md`) | `libc.so` |
| `libsound.so` | ours (`lib/sound`): nodes in the audio graph: sound cards, effects and recorders in software (`lsound.h`; `docs/sound.md`) | `libc.so` |
| `libtls.so`  | Mbed TLS and TF-PSA-Crypto, our TLS layer and HTTP client (`lib/tls.c`, `lib/httpc.c`), the OpenSSL API over Mbed TLS (`lib/ossl`) | `libc.so` |
| `libcurl.so` | libcurl | `libtls.so`, `libz.so` |
| `libz.so`    | zlib | `libc.so` |
| `libpng.so`  | libpng | `libz.so` |
| `libjpeg.so` | IJG libjpeg | `libc.so` |
| `libcjson.so` | cJSON | `libc.so` |
| `libexpat.so` | expat: reading XML, as a stream of events | `libc.so` |
| `liblua.so`  | Lua 5.5: the interpreter, compiler and standard libraries, the whole C API (`lua.h`, `lauxlib.h`, `lualib.h`) | `libc.so` |
| `libfreetype.so` | FreeType 2.15: TrueType, OpenType (TrueType and CFF), Type 1, CID, Type 42, PFR, Windows FNT, PCF, BDF; compressed fonts (`.gz`, `.Z`); colour bitmap glyphs; SDF; the cache, the stroker (`lib/freetype/leptos_ftmodule.h`) | `libpng.so`, `libz.so` |
| `liblept2d.so` | ours (`lib/lept2d`): vector drawing (`lept2d.h`; `docs/lept2d.md`) | `libfreetype.so` |
| `libtextlayout.so` | ours (`lib/textlayout`): paragraphs set into lines (`textlayout.h`) | `liblept2d.so` |
| `libpdfout.so` | ours (`lib/pdfout`): writing PDF files, a page a `liblept2d` canvas (`pdfout.h`) | `liblept2d.so`, `libjpeg.so`, `libz.so` |
| `liboffice.so` | ours (`lib/office`): DOCX and ODT documents set into pages, office files' archives and XML (`doc.h`, `officefile.h`; `docs/office.md`) | `libtextlayout.so`, `libpdfout.so`, `liblept2d.so`, `libexpat.so`, `libimage.so`, `libz.so` |
| `libsheet.so` | ours (`lib/sheet`): spreadsheets without a window and XLSX, ODS and CSV files (`sheet.h`; `docs/sheet.md`) | `liboffice.so`, `libc.so` |
| `libmail.so` | ours (`lib/mail`): electronic mail: MIME messages, IMAP and SMTP over TLS, a folder's copy (`mail.h`; `docs/mail.md`) | `libtls.so`, `libc.so` |
| `libpim.so` | ours (`lib/pim`): calendars and contacts: iCalendar and vCard, events that repeat, CalDAV and CardDAV, a copy kept here (`pim.h`; `docs/pim.md`) | `libcurl.so`, `libexpat.so`, `libc.so` |
| `libprint.so` | ours (`lib/print`): printing: printers found and asked (mDNS, IPP), pages as PDF, PWG raster or URF, the print dialog, the queue (`print.h`; `docs/printing.md`) | `libmgf.so`, `libpdfout.so`, `liblept2d.so`, `libcurl.so`, `libintl.so`, `libc.so` |
| `libogg.so` | libogg: Ogg pages and packets, bit packing | `libc.so` |
| `libvorbis.so` | libvorbis: the Vorbis codec (decoding, and the analysis the encoder uses) | `libogg.so` |
| `libvorbisfile.so` | vorbisfile: open, seek and decode `.ogg` files or streams (your own read/seek callbacks for memory) | `libvorbis.so`, `libogg.so` |
| `libvorbisenc.so` | vorbisenc: setting up the encoder (quality or bitrate) | `libvorbis.so`, `libogg.so` |
| `libaudiodec.so` | ours (`lib/audiodec.h`): sound files, WAV, MP3, FLAC, Ogg Vorbis, from a file or memory; dr_mp3 and dr_flac inside, kept private (see `docs/sound.md`) | `libvorbisfile.so` |
| `libsharpyuv.so` | libwebp's RGB to YUV conversion, for its encoder | `libc.so` |
| `libwebp.so` | WebP decoding and encoding, lossy and lossless, with alpha (`<webp/decode.h>`, `<webp/encode.h>`) | `libsharpyuv.so` |
| `libwebpdemux.so` | reading the WebP container: animation frames, metadata (`<webp/demux.h>`) | `libwebp.so` |
| `libwebpmux.so` | writing it: animations (`WebPAnimEncoder`), metadata (`<webp/mux.h>`) | `libwebp.so` |
| `libtcc.so` | TinyCC: compile C to memory and run it, or to object files and programs (`<libtcc.h>`; `docs/tinycc.md`) | `libc.so` |
| `libffi.so` | libffi: call a function described at run time, make closures (`<ffi.h>`; `docs/libffi.md`) | `libc.so` |
| `libmonocypher.so` | Monocypher: Ed25519, X25519, BLAKE2b, ChaCha20-Poly1305 (`<monocypher.h>`, `<monocypher-ed25519.h>`; `docs/signing.md`) | `libc.so` |
| `libSDL2.so` | SDL 2 with LeptOS's video, audio and filesystem drivers (`"SDL.h"`; `docs/sdl2.md`) | `libgfx.so` |
| `libintl.so` | message translation, gettext-compatible: `gettext`, `ngettext`, `pgettext`, ... (`<libintl.h>`; ours, `lib/intl.c`) | `libc.so` |
| `libimage.so` | ours (`lib/image.h`): load an image to RGBA, from a file or memory, the format told by its first bytes: PNG, JPEG, GIF, BMP, TGA, PNM (stb_image inside, kept private) and WebP (an animation's first frame); and write a PNG | `libwebpdemux.so`, `libz.so` |
| `libGL.so` | ours (`lib/gl`): OpenGL 1.1 in software, and contexts on gfx windows (`<GL/gl.h>`, `<GL/lept.h>`; `docs/opengl.md`) | `libgfx.so` |
| `libGLU.so` | ours (`lib/glu`): GLU's matrices, mipmaps and quadrics (`<GL/glu.h>`) | `libGL.so` |
| `libavutil.so` | FFmpeg's common code (`<libavutil/...>`; `docs/video.md`) | `libc.so` |
| `libswresample.so` | FFmpeg's audio conversion | `libavutil.so` |
| `libswscale.so` | FFmpeg's picture scaling and conversion | `libavutil.so` |
| `libavcodec.so` | FFmpeg's decoders and encoders | `libswresample.so`, `libdav1d.so`, `libz.so` |
| `libavformat.so` | FFmpeg's containers and protocols | `libavcodec.so` |
| `libavfilter.so` | FFmpeg's filters | `libswscale.so`, `libswresample.so` |
| `libavdevice.so` | FFmpeg's devices (none built) | `libavformat.so` |
| `libdav1d.so` | dav1d: AV1 decoding (`<dav1d/dav1d.h>`) | `libc.so` |

`libc.so` and `libgfx.so` are made from the same sources a static app
links (`POSIX_OBJS` is `LIBC_SRC` plus `LIBGFX_SRC`), built a second time
position-independent into `$(BUILD_DIR)/apppic/`. The third-party code is
built `-fPIC` once instead: newlib (`tools/build-newlib.sh`), and Mbed TLS,
libcurl, zlib, libpng, libjpeg, cJSON, Lua and our network layers (their
`mk/*.mk`). Their one archive then serves both a static program and the
shared library. In a static program PIC costs next to nothing.

**Every POSIX app is dynamically linked.** It is linked with `crt0_dyn`
(below), its own objects, its other third-party archives (libgit2,
miniz, NetSurf's, ... stay static, inside the app), and
`--as-needed` with the shared libraries, each before the ones it needs
(`SHARED_LINK_ORDER`). A library becomes a `NEEDED` only if the app uses
it:

| Needs | Apps |
|---|---|
| `libc.so` only | most: `cat`, `ls`, `sh`, ... |
| `libgfx.so` | those with windows, and `nc` and `telnet` (libgfx's line editor, `termline`) |
| `libmgf.so` | the programs made with widgets: `filer`, `formdlg`, `mdedit`, `games`, `docview`, `sheet`, `mail`, `calendar`, `contacts`, `patchbay`, `printset`, ...; `lua` (the `mgf` module); `mgftest` |
| `libgame.so` | `doom`, `games`, `lua` (the `game` module), `gametest` |
| `libdaemon.so` | `ticker`, `lua` (the `daemon` module) |
| `libsound.so` | `patchbay`, `record`, `lsoundtest`, `recordtest`, `sdltest`; SDL `dlopen`s it for the devices to record from |
| `libtls.so` | `curl`, `wget`, `git`, `links`, `socktest`, `ossltest` |
| `libcurl.so` | `netsurf`, `lua` (`audio.radio`), `scpt` (the Software Center's), `libpim.so`, `libprint.so`, `libcurltest` (`ld.so` loads `libtls.so` and `libz.so` through `libcurl.so`'s own `NEEDED`) |
| `libpng.so`, `libjpeg.so`, `libz.so` | `netsurf`, `imgtest` |
| `libcjson.so` | `lua`, `open`, `svcd`, `lpatch`, `devkit`, `games`, `libgame.so`, `jsontest` |
| `libexpat.so` | `expattest`, `libpim.so`; through `liboffice.so`: `docview`, `sheet` |
| `liblua.so` | `lua` (and so every Lua app: LeptOS GP, the calculator, ...), `luatest` |
| `libfreetype.so` | `netsurf`, `fttest`, `liblept2d.so` |
| `liblept2d.so`, `libtextlayout.so` | `docview`, `sheet`, `mail`, `liboffice.so`, `lept2dtest` |
| `libpdfout.so` | `liboffice.so`, `sheet`, `pdfouttest` |
| `liboffice.so` | `docview`, `mail` (HTML messages), `officetest`, `libsheet.so` |
| `libsheet.so` | `sheet`, `sheettest` |
| `libmail.so` | `mail`, `emailtest` |
| `libpim.so` | `calendar`, `contacts`, `pimd`, `mail` (addresses), `pimtest` |
| `libprint.so` | `printd`, `printset`, `lp`, `sheet`, `docview`, `printtest` |
| `libogg.so`, `libvorbis.so`, `libvorbisfile.so`, `libvorbisenc.so` | `vorbistest`, `audiodectest` (through `libaudiodec.so`: `play`, `lua`) |
| `libaudiodec.so` | `play`, `audiodectest`, `lua` (the `audio` module's `audio.load`) |
| `libwebp.so` | `netsurf`, `webptest` |
| `libwebpdemux.so`, `libwebpmux.so` | `webptest` (`libwebpdemux.so` also through `libimage.so`) |
| `libimage.so` | `lua` (`gfx.loadimage`: the EPUB reader's pictures), `imagetest` |
| `libtcc.so` | `tcc`, `tcctest` |
| `libffi.so` | `ffitest`, programs `tcc` compiles with `-lffi` |
| `libmonocypher.so` | `minisign`, `age`, `age-keygen`, `ssh-keygen`, `git`, `cryptotest`, `minisigntest` |
| `libSDL2.so` | `sdldemo`, `sdltest`, `gears`, `ffplay` |
| `libGL.so` | `gears`, `games`, `glinfo`, `gltest` (and every SDL program that opens a GL window: SDL `dlopen`s it) |
| `libGLU.so` | `games`, `glinfo`, `gltest` |
| FFmpeg's seven | `ffmpeg`, `ffprobe`, `ffplay`; `videoplay` (`libavformat.so`, `libavcodec.so`, `libavutil.so`) |
| `libdav1d.so` | through `libavcodec.so` |
| `libintl.so` | the desktop and nearly every program with a window, `libmgf.so`, `libgame.so`, `libprint.so`, `intltest` |

The archives the libraries replace (`SHARED_ARCHIVES`) are left out of a
dynamic app's link; a static one links them as before.

#### Versions

Each library has two numbers (`mk/libversions.mk`), and three names in
`/lib`, as on Linux:

```
/lib/libz.so.1.4.0                     the library: its version
/lib/libz.so.1     -> libz.so.1.4.0    its soname: what programs load
/lib/libz.so       -> libz.so.1        the plain name
```

- The **ABI number** (`1`) is the interface's generation. The library
  records `libz.so.1` as its soname (`-soname`), and a program linked
  against it records that as what it needs (`NEEDED libz.so.1`): `ld.so`
  opens `/lib/libz.so.1`, and the filesystem follows the link.
- The **version** (`1.4.0`) is the release, and always starts with the ABI
  number. A compatible change (a fix, an added function) gets a new
  version: the new file goes in, and the soname link moves to it. Every
  program picks it up at its next start.
- An **incompatible** change (a function removed or changed, a public
  structure or variable of another size) raises the ABI number:
  `libz.so.2.0.0`, with the link `libz.so.2`. It goes in *beside*
  `libz.so.1`, and old programs keep loading the one they were built
  for; only programs built since use the new one.

Ours (`libc`, `libgfx`, `libtls`) start at `1.0.0`. The third-party
libraries keep the ABI number they have upstream (and on Linux), with
their release in the rest:

| Library | Soname | File | Upstream |
|---|---|---|---|
| libc | `libc.so.2` | `libc.so.2.7.0` | newlib + the POSIX layer (ours) |
| libgfx | `libgfx.so.2` | `libgfx.so.2.10.0` | ours (what each release added: `mk/libversions.mk`) |
| mgf | `libmgf.so.1` | `libmgf.so.1.2.0` | ours (1.1: `mgf_stream`; 1.2: `mgf_lineedit_set_room`) |
| game | `libgame.so.1` | `libgame.so.1.0.0` | ours |
| daemon | `libdaemon.so.1` | `libdaemon.so.1.0.0` | ours |
| sound | `libsound.so.1` | `libsound.so.1.1.0` | ours |
| libtls | `libtls.so.1` | `libtls.so.1.0.0` | ours, Mbed TLS 4.1.2 inside |
| libcurl | `libcurl.so.4` | `libcurl.so.4.8.24` | curl 8.24.0 (libcurl's ABI has been 4 since 2006) |
| zlib | `libz.so.1` | `libz.so.1.4.0` | zlib 1.4 |
| libpng | `libpng.so.16` | `libpng.so.16.59.0` | libpng 1.6.59 (the libpng16 ABI) |
| libjpeg | `libjpeg.so.9` | `libjpeg.so.9.6.0` | IJG libjpeg 9f |
| cJSON | `libcjson.so.1` | `libcjson.so.1.7.19` | cJSON 1.7.19 |
| expat | `libexpat.so.1` | `libexpat.so.1.14.0` | expat 2.11.0 (libtool 15:0:14) |
| Lua | `liblua.so.5.5` | `liblua.so.5.5.1` | Lua 5.5.1 (its C API changes with every 5.x, so the ABI is `5.5`, as on Linux distributions) |
| FreeType | `libfreetype.so.6` | `libfreetype.so.6.20.7` | FreeType 2.15.0 (libtool 26.7.20, `docs/VERSIONS.TXT` in its release: the name Linux gives it) |
| libogg | `libogg.so.0` | `libogg.so.0.8.6` | libogg 1.3.6 (libtool 8:6:8) |
| libvorbis | `libvorbis.so.0` | `libvorbis.so.0.4.9` | libvorbis 1.3.7 (4:9:4) |
| vorbisfile | `libvorbisfile.so.3` | `libvorbisfile.so.3.3.8` | libvorbis 1.3.7 (6:8:3) |
| vorbisenc | `libvorbisenc.so.2` | `libvorbisenc.so.2.0.12` | libvorbis 1.3.7 (2:12:0) |
| audiodec | `libaudiodec.so.1` | `libaudiodec.so.1.1.0` | ours (1.1: streams) |
| sharpyuv | `libsharpyuv.so.0` | `libsharpyuv.so.0.1.2` | libwebp 1.6.0 (libtool 1:2:1) |
| libwebp | `libwebp.so.7` | `libwebp.so.7.2.0` | libwebp 1.6.0 (9:0:2) |
| webpdemux | `libwebpdemux.so.2` | `libwebpdemux.so.2.0.17` | libwebp 1.6.0 (2:17:0) |
| webpmux | `libwebpmux.so.3` | `libwebpmux.so.3.1.2` | libwebp 1.6.0 (4:2:1) |
| lept2d | `liblept2d.so.1` | `liblept2d.so.1.0.0` | ours |
| textlayout | `libtextlayout.so.1` | `libtextlayout.so.1.0.0` | ours |
| pdfout | `libpdfout.so.1` | `libpdfout.so.1.0.0` | ours |
| office | `liboffice.so.1` | `liboffice.so.1.0.0` | ours |
| sheet | `libsheet.so.1` | `libsheet.so.1.0.0` | ours |
| mail | `libmail.so.1` | `libmail.so.1.0.0` | ours |
| pim | `libpim.so.1` | `libpim.so.1.0.0` | ours |
| print | `libprint.so.1` | `libprint.so.1.0.0` | ours |
| image | `libimage.so.1` | `libimage.so.1.1.0` | ours (1.1: `image_save_png`) |
| tcc | `libtcc.so.0` | `libtcc.so.0.9.28` | TinyCC 0.9.28rc (upstream gives it no soname) |
| ffi | `libffi.so.8` | `libffi.so.8.5.3` | libffi 3.8.3 (13:3:5) |
| monocypher | `libmonocypher.so.4` | `libmonocypher.so.4.0.3` | Monocypher 4.0.3 (its makefile's soname) |
| SDL2 | `libSDL2.so.0` | `libSDL2.so.0.3200.10` | SDL 2.32.10 (Linux's version numbers; Linux names it `libSDL2-2.0.so.0`) |
| intl | `libintl.so.1` | `libintl.so.1.1.0` | ours (1.1: numbers, sizes, dates) |
| GL | `libGL.so.1` | `libGL.so.1.1.0` | ours (the soname OpenGL has on Linux; 1.1: `lglSetThreads`, more extensions) |
| GLU | `libGLU.so.1` | `libGLU.so.1.0.0` | ours (as Linux's) |
| avutil | `libavutil.so.61` | `libavutil.so.61.19.100` | FFmpeg 9.1 (FFmpeg's own versions, `lib*/version.h`) |
| swresample | `libswresample.so.7` | `libswresample.so.7.6.100` | FFmpeg 9.1 |
| swscale | `libswscale.so.10` | `libswscale.so.10.5.100` | FFmpeg 9.1 |
| avcodec | `libavcodec.so.63` | `libavcodec.so.63.24.100` | FFmpeg 9.1 |
| avformat | `libavformat.so.63` | `libavformat.so.63.16.100` | FFmpeg 9.1 |
| avfilter | `libavfilter.so.12` | `libavfilter.so.12.8.100` | FFmpeg 9.1 |
| avdevice | `libavdevice.so.63` | `libavdevice.so.63.5.100` | FFmpeg 9.1 |
| dav1d | `libdav1d.so.7` | `libdav1d.so.7.0.0` | dav1d 1.5.5 (its API version, `include/dav1d/version.h`, as meson names it) |

The plain name (`libz.so`) is not used by anything on LeptOS today: it is
there for a person (or a future linker on LeptOS) asking for "the current
zlib". In the build tree the libraries keep their plain names; only the
drive has the versions (`mk/drive.mk`). The links are made by `mkratfs`
(`path@target` items) and are root's, like `/lib` itself.

When updating a library in `third_party/`, update its line in
`mk/libversions.mk` too. The build refuses a version that does not start
with its ABI number. A changed ABI number relinks the libraries and every
program, so they record the new soname.

An app that must not depend on `/lib` (one that runs before the drive is
readable, as a boot module would: none is today) can stay static, with its
own copy of everything, by saying so in its `apps/<app>/app.mk`:

```make
APP_STATIC_cat := 1
```

The apps' sizes, in bytes, stripped as on the drive, as more libraries
were shared: static; `libc.so` and `libgfx.so` (step 4); `libtls.so` and
`libcurl.so`; then `libz.so`, `libpng.so`, `libjpeg.so` and `libcjson.so`.

| App           | Static     | libc, libgfx | + tls, curl | + z, png, jpeg, cjson |
|---------------|------------|--------------|-------------|-----------------------|
| `cat`         | 73 616     | 13 472       | 13 472      | 13 472                |
| `formdlg`     | 180 264    | 46 424       | 46 424      | 46 424                |
| `desktop`     | 130 992    | 21 736       | 21 736      | 21 736                |
| `lua`         | 471 640    | 288 088      | 288 088     | 283 960               |
| `doom`        | 518 296    | 400 888      | 400 888     | 400 888               |
| `curl`        | 577 808    | 468 568      | 17 568      | 17 568                |
| `wget`        | 577 808    | 464 472      | 17 568      | 17 568                |
| `libcurltest` | 1 018 096  | 917 016      | 17 496      | 17 496                |
| `imgtest`     | 376 752    | 271 520      | 271 520     | 13 400                |
| `git`         | 1 814 112  | 1 663 360    | 1 220 616   | 1 220 616             |
| `links`       | 2 005 312  | 1 866 776    | 1 440 424   | 1 440 424             |
| `netsurf`     | 3 703 360  | 3 532 016    | 2 657 232   | 2 415 568             |
| all 50 apps   | 17 391 136 | 12 973 240   | 8 542 152   | 8 033 744             |
| the libraries | none       | 896 280      | 2 339 640   | 2 848 632             |
| **in all**    | **17 391 136** | **13 869 520** | **10 881 792** | **10 882 376** |

That is 6.5 MB (37%) less than static. The small tools gained from
`libc.so`: each carried about 60 KB of newlib and the POSIX layer. The
network programs gained from `libtls.so`: each carried its own Mbed TLS,
about 450 KB.

The last four libraries **save no space**: the total grew by 584 bytes.
Each has only two or three users, and a shared library holds all of its
archive, while a static program took only the parts it called. They are
shared for the other reason: one copy to fix, which every program that
uses it picks up without being rebuilt. What still makes the big apps big
is libraries only they use (libgit2, NetSurf's, Links), where sharing would
save nothing.

The libraries' sizes in the build of 1 January 2027, stripped:

| Library | Bytes |
|---|---|
| `libc.so` | 1 007 832 |
| `libgfx.so` | 160 920 |
| `libmgf.so` | 165 088 |
| `libgame.so` | 25 600 |
| `libdaemon.so` | 13 384 |
| `libsound.so` | 13 248 |
| `libtls.so` | 755 352 |
| `libcurl.so` | 630 312 |
| `libz.so` | 91 208 |
| `libpng.so` | 197 776 |
| `libjpeg.so` | 230 464 |
| `libcjson.so` | 29 864 |
| `libexpat.so` | 177 288 |
| `liblua.so` | 246 928 |
| `libfreetype.so` | 717 976 |
| `liblept2d.so` | 46 216 |
| `libtextlayout.so` | 42 120 |
| `libpdfout.so` | 42 040 |
| `liboffice.so` | 165 000 |
| `libsheet.so` | 365 696 |
| `libmail.so` | 255 040 |
| `libpim.so` | 91 264 |
| `libprint.so` | 66 784 |
| `libogg.so` | 33 864 |
| `libvorbis.so` | 169 040 |
| `libvorbisfile.so` | 33 864 |
| `libvorbisenc.so` | 693 456 (most of it the encoder's tuning tables) |
| `libaudiodec.so` | 120 112 |
| `libsharpyuv.so` | 25 760 |
| `libwebp.so` | 484 816 |
| `libwebpdemux.so` | 17 480 |
| `libwebpmux.so` | 46 088 |
| `libimage.so` | 62 616 |
| `libtcc.so` | 312 616 |
| `libffi.so` | 42 256 |
| `libmonocypher.so` | 62 400 |
| `libSDL2.so` | 1 095 472 |
| `libintl.so` | 25 864 |
| `libGL.so` | 218 320 |
| `libGLU.so` | 25 536 |
| `libavutil.so` | 968 008 |
| `libswresample.so` | 140 424 |
| `libswscale.so` | 2 151 640 |
| `libavcodec.so` | 8 786 848 (the decoders' tables and assembly) |
| `libavformat.so` | 1 266 904 |
| `libavfilter.so` | 279 624 |
| `libavdevice.so` | 17 344 |
| `libdav1d.so` | 2 032 896 |

The smallest apps all come out at 13 472 bytes: `-z separate-code` puts
the headers, the code, the constants and the data on pages of their own
(4 KiB each), so code and data are never on one page that would need to be
both writable and executable.

#### Lua in another app

`liblua.so` lets any POSIX app run Lua code with the one shared copy that
`/bin/lua` uses. Include Lua's headers and call its C API; the build does
the rest (Lua's archive is in `SHARED_ARCHIVES`, so the app gets
`NEEDED liblua.so.5.5` instead of a copy):

```c
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

lua_State *L = luaL_newstate();
luaL_openlibs(L);                       /* the standard libraries */
if (luaL_dostring(L, "return 6 * 7") == LUA_OK)
    printf("%d\n", (int)lua_tointeger(L, -1));
else
    printf("error: %s\n", lua_tostring(L, -1));
lua_close(L);
```

`apps/luatest/luatest.c` is a complete example. Only Lua itself is in the
library: the LeptOS modules `/bin/lua` adds (`gfx`, `sys`, `audio`, `zip`, ...,
in `apps/lua/`) are part of that program, so another app that wants them
links their sources too. Lua finds `require`d modules in `/lib/lua`, then
the working directory; C modules (`.so` files, loaded with `dlopen`) only
in `/lib/lua` (`lua_api.md`, "C modules").

#### All of newlib, but not quite

A static link takes an archive member only when something still needs
one of its symbols. A shared library cannot know what later apps will
call, so newlib goes in whole (`--whole-archive`). That brings in members
no static link ever took, and some of them do not link:

- **Duplicates.** The POSIX layer has its own `environ` and `rename()`,
  and newlib's `libm.a` repeats helpers that `libc.a` already has
  (`frexp`, `isnan`, `ldexp`, ...). In a static link the first definition
  simply made the other member unneeded; linked whole, they clash.
- **The unbuildable.** Some members need what LeptOS does not have:
  the `ndbm` database's page code needed
  `sigprocmask` (there since the signals, and `ndbm` with it), `init`/`fini` need a C runtime's `_init`/`_fini`, and a
  few `long double` complex functions are built on others newlib lacks.
  `ld -shared` accepts undefined symbols, so these would only fail when an
  app is linked, or when `ld.so` loads the library.

**`tools/shlib-archives.sh`** copies newlib's archives to
`$(BUILD_DIR)/shlib/` without those members. It drops the duplicates
first, then any member that needs a symbol nothing provides, and repeats
until nothing changes (dropping one member can strand another: `ndbm`
needed `hash`, which needs `hash_page`, which needed `sigprocmask`). It
prints each member it drops and why. Then **`tools/shlib-check.sh`**
checks each finished library: every symbol it needs must come from the
libraries it is linked against, or be one the program supplies (`main`,
`posix_stack_size`). Weak references may stay undefined.

#### Starting a dynamic POSIX app

A static app starts at `crt0.asm`, which calls `posix_start`; that runs the
program's constructors from `__init_array_start` to `__init_array_end`,
symbols the program's link defines. In `libc.so` those names would be
`libc.so`'s own lists (which `ld.so` has already run), so a dynamic app
starts at **`posix/crt0_dyn.asm`** instead. It is linked into the program,
so it can see the program's own lists, and passes them on:

    posix_start_dyn(argc, argv, init_start, init_end, fini_start, fini_end, ldso_api)

`posix_start`'s references to the list symbols are weak: in `libc.so`
nothing defines them, and they are 0 there (unused: a dynamic app never
calls `posix_start`). `posix_call_on_stack`, which runs `main` on a larger
stack when an app asks for one, moved from `crt0.asm` to `posix/stack.asm`
so that it can live in `libc.so`.

`main` and `posix_stack_size` are the other way round: `libc.so` uses
them, the program defines them. The linker exports them from the program
because a library on its link line needs them, and `ld.so` finds them
there (the program is searched first).

One catch: `ld` takes nothing out of a static archive for a shared
library's sake. Links keeps its `main` in its own archive (`liblinks.a`);
statically linked, the POSIX layer's call to `main` pulled it out, but in
`libc.so` that call no longer counts, and the link failed with
"`libc.so`: undefined reference to `main`". So every dynamic app is linked
with `-u main`: the program itself needs `main`, wherever it is.

**What an app may still override.** If an app defines a function
`libc.so` also has, the app's wins, for `libc.so`'s own calls too (the
program is searched first), as it did in a static link. Two apps do:
`links` brings its own `memrchr` and `tempnam`, NetSurf its own
`strcasestr` and `strchrnul`. `nm -D --defined-only` on a program lists
what it exports to the libraries; besides `main`, it should be only
newlib variables (`_impure_ptr`, `environ`, `_ctype_`, `optarg`, ...),
the program's copies of them (COPY, above).

### The tests

| Test           | Checks                                                        |
|----------------|---------------------------------------------------------------|
| `mprotecttest` | mprotect: W^X, refusals, faults on forbidden access           |
| `dynhello`     | a program linked against `libdyn0.so` starts through `ld.so`  |
| `dyntest`      | two libraries (`libdyn1.so` needs `libdyn2.so`): calls, COPY, RELATIVE, one address per function, constructor order, code not writable, a missing library (`dynmissing`, exit 127) |
| `privlib`      | a pack's own libraries, started by `init`: `/apps/tests/lib/libpriv.so` through RUNPATH `$ORIGIN/../lib`, and `libpriv2.so` through `libpriv.so`'s own `$ORIGIN`; `dlopen("libpriv2.so")` by its bare name |
| `privtest`     | `privlib` through `posix_spawn`; `privescape`, whose RUNPATH leaves the pack for `/tmp/privlib` (the libraries copied there), and a copy of `privlib` with its libraries in `/tmp/privx/{bin,lib}`: both refused (exit 127) |

They are boot tests (`tests.list` in the `tests` pack; `boot.md`) and
log PASS/FAIL to the kernel log.

`libc.so` and `libgfx.so` are tested by their users. Every POSIX test in
the `tests` pack (`posixtest`, `luatest`, `jsontest`, `gittest`,
`libcurltest`, `nslibtest`, `imgtest`, `ossltest`, ...) is itself a
dynamically linked app, so the boot tests exercise them; they must report
exactly what they did when linked static. `fttest` checks `libfreetype.so`
beyond what NetSurf uses: every font module registered, a TrueType glyph
drawn smooth, monochrome and as a distance field, the stroker, and a BDF
font read from memory, plain and through the gzip module (on `libz.so`).
`vorbistest` checks the four Ogg and Vorbis libraries with no file: it
encodes a second of a 440 Hz tone, decodes it back through vorbisfile's
callbacks from memory (format, length, a comment tag, the pitch, the
error against the tone), and seeks. `audiodectest` checks `libaudiodec.so`:
the test MP3 and FLAC sounds (pitch, seek), 24-bit and float WAV made in
memory, an Ogg Vorbis tone from memory and from `/tmp/tone.ogg` (which
`play` then plays), and its error codes. `webptest` checks the WebP
libraries: a lossless round trip (the same pixels), lossy at quality 90
(its features, PSNR), a three-frame animation encoded and decoded frame by
frame, an XMP chunk through the muxer and demuxer; it writes
`/tmp/webptest/index.html`, a page NetSurf shows the two images on.
`imagetest` checks `libimage.so`: libjpeg's and libpng's reference images
(the JPEG against IJG's own decode of it, within rounding), webptest's two
WebP files, a GIF, BMP and TGA built in memory, the size without decoding,
and the errors (not an image, a cut-off PNG, a missing file, a 20000x20000
header refused before its pixels are allocated). `dltest` checks
`dlopen`: `libdyn1.so` with `libdyn2.so` (constructors, in order, once),
a symbol through a dependency, `/lib/libz.so` and `libz.so.1` as one
library, `libimage.so.1` with its three WebP libraries, a library with
thread-locals, the errors, and a `dlopen` that works after them. `tcctest` and the TinyCC runs are in
`docs/tinycc.md`, `ffitest` in `docs/libffi.md`, `cryptotest` in `docs/signing.md`. Beyond those: the desktop, a
Terminal (`sh`, `cat`, `lua`), Appearance (`formdlg`), Doom, LeptOS GP,
Links and NetSurf, started from the desktop. A library `ld.so` cannot
load, or a symbol it cannot find, ends the app with exit code 127 and a
line in the kernel log: `ld.so: formdlg: undefined symbol ...`.

### When a program will not start

`ld.so` says why in one line, `ld.so: <program>: <what>`, in the kernel
log (the Kernel journal window; not the terminal: the loader is a native
program, which writes with `sys_write`), and the program exits with 127.
(applaunch's crash logs are for programs that were killed, code 128 and
up, so a program `ld.so` refused leaves none: look in the journal.)

| Message | Cause | Fix |
|---|---|---|
| `cannot open /lib/<name>` | the library, or its soname link (`libz.so.1`), is not in `/lib`; or the program was built for another ABI (`libz.so.2`) than the one installed | add it to `SHLIB_NAMES` (`mk/libversions.mk`); `ls -l /lib` shows the links; after changing the drive's file list, delete `drive.img` so it is rebuilt |
| `undefined symbol <name>` | no loaded file defines it: a library on the drive older than the program, or a symbol `shlib-check.sh` let through as weak but used | rebuild; check the library with `nm -D --undefined-only` |
| `variable changed size in its library: <name>` | the program was linked against a library whose variable had another size (COPY) | relink the program against the library on the drive |
| `<lib> has relocations in its code (not built with -fPIC)` | an object in the library was built without `-fPIC` | build it in the `pic/` or `apppic/` tree |
| `<lib> has no symbol table (link with --hash-style=sysv)` | linked with only the GNU hash table, which `ld.so` does not read | `SO_LDFLAGS` |
| `<lib> has a writable and executable segment` | refused: W^X | usually a hand-written linker script or an assembly section without flags |
| `unsupported relocation type in <lib>` | a relocation the loader does not handle (`IRELATIVE`, ...) | see "Relocation types": a new kind of code |
| `needs a library with a bad name: <name>` | a `NEEDED` entry with a `/` or too long | libraries are named, never pathed: `-soname libx.so` |
| `<lib> is not an x86-64 shared library`, `has a bad segment`, `has too many segments`, `has no segments or no dynamic table` | a damaged or foreign file in `/lib` | replace it |
| `needs too many libraries; at <name>`, `out of memory for <lib>` | limits | `MAX_OBJECTS` in `ldso.c`; memory |

A static check before booting: `readelf -d app.elf` (what it needs),
`readelf --dyn-syms -W lib.so` (what it offers), `readelf -r -W app.elf`
(the relocations `ld.so` will apply: their types must all be in the table
under "Relocation types").

### The files

| File | What |
|---|---|
| `src/kernel/process/elf.c` | `PT_INTERP`: maps `ld.so` (boot module `ldso`) beside the program |
| `src/kernel/process/usermem.c` | `usermem_mprotect`, `SYS_MPROTECT` (33) |
| `src/user/ldso/ldso.c`, `jump.asm` | the dynamic loader |
| `src/user/Makefile` | `LDSO`, `SO_LDFLAGS`, `DYN_LDFLAGS`, the `pic/` tree, the dyntest libraries; `LIBC_SRC` and `LIBGFX_SRC` |
| `src/user/mk/sharedlibs.mk` | the shared libraries, `SHARED_ARCHIVES`, `APP_STATIC_<app>`, the dynamic app rule |
| `src/user/mk/mbedtls.mk`, `net.mk`, `curl.mk`, `zlib.mk`, `png.mk`, `jpeg.mk`, `cjson.mk` | those libraries' objects, built `-fPIC` |
| `src/user/posix/crt0_dyn.asm` | a dynamic app's start code |
| `src/user/posix/stack.asm` | `posix_call_on_stack` (in `libc.so`) |
| `src/user/posix/posix.c` | `posix_start` (static), `posix_start_dyn` (dynamic) |
| `tools/build-newlib.sh` | newlib, built `-fPIC` |
| `tools/shlib-archives.sh` | newlib's archives without the members that cannot go in whole |
| `tools/shlib-check.sh` | fails a library that needs a symbol nothing provides |
| `mk/libversions.mk` | each library's ABI number and version: its soname and file name |
| `tools/mkratfs/mkratfs.c` | the drive image; `path@target` items make the links in `/lib` |
| `mk/drive.mk` | `DRIVE_LIBS`: what goes in `/lib` |
| `src/user/dyntest/`, `src/user/programs/mprotecttest/` | the tests |

### Adding a shared library

As the third-party ones were; `libfreetype.so` was made this way (its
lines are the example):

1. **Objects, position-independent.** Add `-fPIC` to the library's
   compile command in its `mk/<lib>.mk`, after `APP_CFLAGS` (whose
   `-fno-pic` it must override: the last one wins). Its one archive then
   serves both kinds of program.
2. **Its versions.** In `mk/libversions.mk`: `freetype` in `SHLIB_NAMES`,
   `SHLIB_ABI_freetype := 6` (FreeType's soname number upstream) and
   `SHLIB_VERSION_freetype := 6.20.7` (the file name Linux gives that
   release).
3. **The library.** In `sharedlibs.mk`, as for `libz.so`:
   `$(LD) $(SO_LDFLAGS) -soname $(call shlib_soname,freetype) -o $@ --whole-archive $(FT_LIB) --no-whole-archive <the libraries it needs> $(LIBC_SO)`.
   Whole: an app may call any of it. Linking it against the libraries it
   needs records them, so `ld.so` loads them for anyone who loads it. Then
   `sh ../../tools/shlib-check.sh $@ "" <the same libraries>`.
4. **The apps.** Put the library in `SHARED_LINK_ORDER`, before the ones
   it needs, and its archive in `SHARED_ARCHIVES`, so dynamic apps link
   the library instead. Apps that use it will name its soname in
   `NEEDED`; the others will not.
5. **The other libraries.** If a shared library carried a private copy
   (as `libcurl.so` did with zlib, `--exclude-libs`), link it against the
   new library instead.
6. **The build and the drive.** Add the build output to `SHARED_LIBS` so
   `make all` builds it. The drive takes every name in `SHLIB_NAMES`, with
   its links, by itself (`mk/drive.mk`).
7. **Test** as for step 4: the boot tests that use it must report what
   they did before, and the program's own screens (NetSurf's pages) look
   as they did. A library more programs may use than do today deserves a
   boot test of its own (`fttest` for FreeType).

Weigh it first: with one user, a shared library saves nothing (see the
sizes above) and costs a little at every start.

A library that is not LeptOS's comes in a pack: an app's own in its `lib/`
("A pack's own libraries"), one others share as a library pack ("Library
packs").

### Not done

Left out on purpose, each a project of its own:

- **Sharing memory.** The libraries are on the drive once, but each
  process gets its own copy in memory: `ld.so` reads the file into fresh
  pages. Sharing the code pages between processes needs file-backed
  `mmap`, which the kernel does not have (it reads no files). So far this
  saves drive space and relinking, not memory.
- **`LD_LIBRARY_PATH`** or any search path: `/lib`, `/usr/local/lib`
  (root's too), and a pack's own `lib/` through `$ORIGIN` ("A pack's own
  libraries"). A path from the
  environment would let a user hand `sudo` a library of their own.
- **Lazy binding.** Every symbol is bound before the program starts
  (`-z now`). Programs start a little slower and never fail halfway
  through.
- **The program's RELRO.** Libraries get their RELRO part read-only; the
  program's own stays writable. (The kernel tells `ld.so` where the
  program's headers are, but it uses them only for the thread-locals and
  to check `RAT_EXE`.)
- **Symbol versions.** Libraries have version numbers (see "Versions"),
  but single symbols do not (glibc's `memcpy@GLIBC_2.14`). The ABI number
  is kept by hand: nothing checks that a change was compatible. Raise it
  for a change that is not, or an old program may fail with "undefined
  symbol", or, if a structure changed size, misbehave without any message.
- **Native programs.** The services and drivers stay static. Some start
  from GRUB modules before any filesystem is up, so they could not read
  `/lib`.

---

## Part 2: co-op version: your pieces

Each step of the phase, with the one piece the user would have written.
Claude would have written everything around it and left the function
with its signature, a comment and a `TODO`.

### Step 1: the kernel half

**Your piece: `usermem_mprotect`** in `src/kernel/process/usermem.c`.

```c
int64_t usermem_mprotect(struct process *self, uint64_t addr,
                         uint64_t len, uint64_t prot);
```

What it must do:

1. Refuse `len == 0` and unknown bits in `prot` (`RAT_EINVAL`).
2. Refuse write together with execute (`RAT_EPERM`): W^X.
3. Round `len` up to whole pages; the range must be page-aligned, above
   page 0 and inside user space without wrapping around (`range_ok`
   already does all of that).
4. Refuse shared memory (`shm_overlaps`, `RAT_EPERM`).
5. Look at **every** page before changing **any**: a page that is not
   mapped is `RAT_EFAULT`, a page with `PTE_NOT_OWNED` is `RAT_EPERM`.
6. Then set each page's `PTE_WRITABLE` and `PTE_NX` bits
   (`vmm_set_access_in`, which also flushes the TLB entry).

Done when: `mprotecttest` prints `PASS all` at boot.

Pitfalls:

- **Changing pages as you go**: a call refused at the third page has
  already changed the first two. The test "a refused call changes
  nothing" catches it.
- **Forgetting the TLB**: the CPU keeps a page's old permissions cached;
  the test "rewritten code runs" makes a page executable, writable and
  executable again, and fails if a stale entry survives.
- **`addr + len` overflowing**: a huge length wraps around to a small end
  address and passes a naive `end <= USER_SPACE_END`.
- **NX without NXE**: on a CPU without no-execute support the NX bit is
  reserved and setting it faults; `vmm_set_access_in` only uses it when
  `vmm_nx_enabled()`.

Further reading in the code: `elf_load` in `src/kernel/process/elf.c`,
how the kernel maps the interpreter beside the program. It would have
been a good second piece: check that `PT_INTERP` names exactly
`/lib/ld.so` (bounds-checked: the bytes come from an untrusted file), load
the boot module with the same `load_segment`, and refuse an interpreter
that itself names an interpreter.

### Step 2: the loader

**Your pieces: `find_in` and `relocate_table`** in `src/user/ldso/ldso.c`
(the rest of the loader, reading files and placing segments, would have
been Claude's).

```c
static uint64_t find_in(const struct object *o, const char *name, uint32_t hash,
                        enum lookup why, const struct elf_sym **found);
static void relocate_table(struct object *o, const struct elf_rela *r, uint64_t bytes);
```

`find_in`, one object's symbol lookup through its sysv hash table:

1. `o->hash` is `nbucket, nchain, buckets[nbucket], chains[nchain]`.
2. Start at `buckets[hash % nbucket]`; follow `chains[i]` until 0.
3. A match is a global or weak symbol with that name that is a
   definition: `shndx != SHN_UNDEF`, except the canonical-address case
   (undefined, value not 0) when `why == FOR_POINTER`.
4. Return `o->base + value`, and the symbol through `found`.

`relocate_table`, for each entry: the type is the low 32 bits of `info`,
the symbol index the high 32; the place to write is `base + offset`.
`RELATIVE` needs no symbol; the others look the symbol up (`lookup`, with
`FOR_CALL` for `JUMP_SLOT`, `FOR_COPY` for `COPY`), and an undefined weak
symbol is 0. Anything else is an error.

Done when: `dyntest` prints `PASS all` at boot.

Pitfalls:

- **The canonical address both ways**: count it for calls and the
  program's PLT calls itself (dyntest hangs: no PASS line at all); skip
  it for pointers and "one function, one address" fails.
- **COPY looking in the program**: it finds the program's own (still
  zero) copy and copies it onto itself. A copy must start at the
  libraries.
- **Relocating the program first**: a COPY then copies a library
  variable before its library relocated it (a pointer would be its
  unrelocated offset). The loader's main relocates in reverse load order.
- **`hash % nbucket` with `nbucket` 0**: a library with no symbols; check
  first.
- **Adding the base twice**: the program's base is 0 and its addresses
  are absolute; a library's `offset`, `value` and `addend` are relative to
  its base. Using `o->base` everywhere handles both.


### Step 3: libc.so and libgfx.so

**Your piece: `_start`** in `src/user/posix/crt0_dyn.asm`, the start code
of a dynamically linked POSIX app (the build rules, the archive filter and
`posix_start_dyn` would have been Claude's).

```nasm
_start:     ; rdi = argc, rsi = argv, from the kernel through ld.so
```

What it must do:

1. Clear `rbp`: the outermost frame, where a debugger's stack walk stops.
2. Load the program's own `__init_array_start`, `__init_array_end`,
   `__fini_array_start` and `__fini_array_end` into `rdx`, `rcx`, `r8`
   and `r9`: the third to sixth arguments.
3. Leave `rdi` and `rsi` untouched, and call `posix_start_dyn`. It never
   returns; a `jmp` to itself after the call is a safety net.

Done when: `cat` prints a file in a Terminal, and Appearance opens its
form (both are dynamic).

Pitfalls:

- **Using `posix_start`**: it links (libc.so has it), and the app runs, but
  its constructors never do: `posix_start` reads `libc.so`'s lists, not
  the program's. An app whose global objects are set up by constructors
  misbehaves later, far from the cause.
- **Disturbing `rdi`/`rsi`** before the call: argc and argv are lost, and
  every app starts with no arguments.
- **Pushing something** before the call: the kernel (and `ld.so`) start the
  program with `rsp` 16-byte aligned, and `call` pushes 8 more, exactly
  what a C function expects. One extra push misaligns it, and the first
  aligned SSE store to the stack faults: `movaps`, which gcc uses, for
  example, in a variadic function's prologue (`printf`) to save the
  `xmm` registers.
- **`mov rdx, __init_array_start`** instead of `lea rdx, [rel ...]`: both
  work in a program at `0x400000` (`mov` with a 64-bit immediate is just
  longer), but the `rel` form is the habit to keep: it also works in
  position-independent code.

A second piece, had there been time: **the duplicate pass of
`tools/shlib-archives.sh`**. Given the symbols the POSIX layer defines and
`nm -A` of the archives, list the members that define one of them, or a
symbol an earlier archive already defines. Done when `libc.so` links with
no "multiple definition" errors, and `rename` in `libc.so` is the POSIX
layer's: `nm libc.so` (before stripping) shows `rename` from `syscalls.c`,
and a dynamically linked `mv`, which calls `rename()`, still moves files.

### Step 4: every POSIX app

**Your piece: the rule that picks the apps** in `src/user/mk/sharedlibs.mk`:
two variables from the list of apps (`APPS`, their ELF files `APP_ELFS`).

```make
APP_STATIC_ELFS := ...   # the apps whose app.mk sets APP_STATIC_<app>
APP_DYN_ELFS    := ...   # all the others
```

What it must do:

1. For each app name `a` in `APPS`, keep `$(BUILD_DIR)/a.elf` if
   `APP_STATIC_a` is set (`$(foreach ...)` and `$(if ...)`).
2. The dynamic apps are the rest of `APP_ELFS` (`$(filter-out ...)`).
3. Nothing else changes: the Makefile's static rule already uses
   `APP_STATIC_ELFS`, the dynamic rule `APP_DYN_ELFS`.

Done when: `readelf -l` shows an `INTERP` in every app but one you set
`APP_STATIC_` for, and the boot tests report what they did before.

Pitfalls:

- **An app in both lists**, or in neither: make complains about two rules
  for one target ("overriding recipe"), or the app is not built at all
  and the drive build fails on the missing file. The two must be a
  partition of `APP_ELFS`.
- **`:=` versus `=`**: the app.mk files are read before the fragment, so
  `:=` sees their settings. Read before them, the list would always be
  empty, with no error.
- **Testing too little.** "It boots" is not the test: compare the whole
  boot log's PASS lines with a static build's (sort out timings and pids
  first). The one difference this step found was good news: `fstest`'s
  large-file test, skipped for lack of space before, ran again with the
  apps 3.5 MB smaller.

And one to find rather than write: **why `links` would not link.** The
error, "`libc.so`: undefined reference to `main`", names the wrong file;
`readelf -s` on `liblinks.a` shows where `main` really is, and the answer
is `-u main` (Part 1).

### Step 5: the docs

No code piece. In co-op the docs would still be Claude's, but the user
would have done one exercise to check that the parts fit in their head:
take a dynamically linked app, and explain every line of

```sh
readelf -l -d -r --dyn-syms -W <build dir>/user/formdlg.elf
```

(the build directory is `build/`, or `~/.cache/ratkernel/...` when the
tree is on a Windows drive under WSL)

which segment the kernel maps and which `ld.so` reads (`INTERP`,
`DYNAMIC`), why it needs two libraries and in that order, what each
relocation will write and where, and why the few symbols it exports are
there. Done when every relocation type in it can be found in Part 1's
table, and each export in the paragraph "What an app may still override".

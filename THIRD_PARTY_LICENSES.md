# Licenses

This repository's own work is under the MIT license ([LICENSE](LICENSE)): the
examples but for those named below, the C++ and test tools, and the ports'
build scripts, tests and READMEs.

What comes from LeptOS's build (its headers, libraries, start code, tools,
documents and simulator: the files `.devkit` lists, but for other projects'
headers) is LeptOS's: GPL-2.0-or-later, with an exception that lets you
distribute programs which use them under any terms (`licenses/LeptOS.txt`).
The templates may be used for anything, without conditions. The libraries and
the simulator have other people's work in them too: `licenses/README`.

Work of others in this repository keeps its own license. Where a file has a
notice of its own, that notice counts.

## Ports

A port fetches its project's source when it is built. In its folder,
`leptos.patch`, `files/` and other code that becomes part of the project are
under the project's license, which is the folder's `LICENSE`. So is what the
port builds, along with the licenses of the libraries inside it.

| Port | License |
|---|---|
| `7zip` | LGPL-2.1-or-later; the RAR code with the unRAR restriction (it may not be used to make a RAR packer); some parts BSD |
| `bat`, `hexyl` | MIT or Apache-2.0, as you choose (their `LICENSE` is the MIT one); the libraries, and the syntaxes and themes in bat, have others: the pack's `LICENSE-THIRD-PARTY` |
| `clang`, `clang-native`, `libcxx` | Apache-2.0 with LLVM exceptions |
| `cmake` | BSD-3-Clause |
| `cpython-3.13` | Python Software Foundation License |
| `dropbear` | MIT and similar (several authors) |
| `fd` | MIT or Apache-2.0, as you choose (its `LICENSE` is the MIT one); the libraries in it have others, all in the pack's `LICENSE-THIRD-PARTY` |
| `go` | BSD-3-Clause |
| `jackdaw` | GPL-3.0-or-later; SDL_ttf in it: zlib |
| `libuv` | MIT |
| `linux` | its own files MIT; the pack has the Linux kernel (GPL-2.0) and Alpine Linux (many licenses, by package); `SOURCES` in the pack says where their source is |
| `luajit` | MIT |
| `make` | GPL-3.0-or-later |
| `micro` | MIT; the libraries in it, some of them patched: `LICENSE-THIRD-PARTY` |
| `nano` | GPL-3.0-or-later |
| `nasm` | BSD-2-Clause |
| `ncurses` | MIT-X11 |
| `ninja` | Apache-2.0 |
| `node` | MIT; the libraries in it have others, all in its `LICENSE` |
| `openal` | LGPL-2.0-or-later |
| `pdfview` | its own files MIT; MuPDF is AGPL-3.0, so the pack is too |
| `quickjs-ng` | MIT |
| `ripgrep` | MIT or Unlicense, as you choose (its `LICENSE` is the MIT one); the libraries in it, PCRE2 (BSD-3-Clause) among them, have others, all in the pack's `LICENSE-THIRD-PARTY` |
| `rsync` | GPL-3.0-or-later, with popt (MIT) and zlib inside |
| `rust` | MIT or Apache-2.0, as you choose (`LICENSE-MIT`, `LICENSE-APACHE`); `crates/`: each patch under its crate's license, MIT for all of them; the changes to LLVM's libunwind: Apache-2.0 with LLVM exceptions (`../libcxx/LICENSE`) |
| `schismtracker` | GPL-2.0-or-later; utf8proc in it: MIT |
| `sqlite` | public domain |
| `v8` | BSD-3-Clause |
| `vim` | the Vim license (free, GPL-compatible) |
| `vnc`, `vncview` | GPL-2.0-or-later, the programs written for it (`vncd`, `vncview`, `vncpasswd`) too: they are linked with LibVNCServer |
| `xz` | 0BSD |

## Examples

`examples/sacl` has licenses of its own: the engine (`src/`, `tools/cell.c`)
LGPL-2.1, `include/sacl_effect.h` MIT, the rest (its window, tools, tests and
pedals) GPL-2.0. `LICENSE`, `LICENSE.LGPL` and its README say more.

The chess pieces in `examples/chess-teacher/assets/pieces/` are pictures of
characters of the DejaVu Sans font (dejavu-fonts.github.io), which may be
used and changed freely; its own changes to Bitstream Vera are in the public
domain.

## Headers in `include/`

| Headers | License | Text |
|---|---|---|
| the C library (newlib) | BSD and similar, by file | `licenses/newlib.txt`, the files |
| `libav*/`, `libsw*/` (FFmpeg) | LGPL-2.1-or-later | `licenses/ffmpeg.txt` |
| `libtcc.h` (TinyCC) | LGPL-2.1-or-later | `licenses/tinycc.txt` |
| `curl/` | curl | `licenses/curl.txt` |
| `freetype2/` | FreeType License (or GPL-2.0) | `licenses/freetype.txt` |
| `png*.h` | libpng | `licenses/libpng.txt` |
| `jpeglib.h`, `jconfig.h`, `jerror.h`, `jmorecfg.h` | Independent JPEG Group | `licenses/libjpeg.txt` |
| `webp/` | BSD-3-Clause | `licenses/libwebp.txt` |
| `ogg/`, `vorbis/` | BSD-3-Clause | `licenses/xiph.txt` |
| `dav1d/` | BSD-2-Clause | the files |
| `monocypher*.h` | BSD-2-Clause or CC0-1.0 | the files |
| `SDL2/`, `zlib.h`, `zconf.h` | zlib | the files |
| `lua*.h`, `lauxlib.h` | MIT | `lua.h` |
| `expat*.h` | MIT | `licenses/expat.txt` |
| `cJSON.h`, `ffi*.h`, `KHR/` | MIT | the files |
| `GL/` | MIT; `glu.h`: SGI Free Software License B | the files |

This software is based in part on the work of the Independent JPEG Group.
Portions of this software are copyright © The FreeType Project
(www.freetype.org). All rights reserved.

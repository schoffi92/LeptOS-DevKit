# PDF Reader for LeptOS

`pdfview.lapp`: opens PDF files in a window. The program is this port's own (C, on
[MGF](../../docs/mgf.md)); [MuPDF](https://mupdf.com) 1.28.7 reads and draws the files.

```sh
./build.sh          # fetch (69 MB), build: pdfview.lapp (on Linux or WSL)
./build.sh clean
sudo pkg install pdfview.lapp
```

On LeptOS itself, `devkit install pdfview` builds and installs it
(`build-leptos.sh`).

Once it is installed, `.pdf` files open in it from Files. From a shell:

```sh
pdfview manual.pdf          # where you left it
pdfview manual.pdf 12       # at page 12
```

## Use

| Keys | |
|---|---|
| Arrows, the wheel, Page Up/Down, Space | scroll |
| `n`, `p`; Home, End | next and previous page; the beginning, the end |
| Ctrl+G | to a page, by its number |
| `+`, `-`, Ctrl and the wheel | bigger, smaller |
| Ctrl+0, Ctrl+1, Ctrl+2 | actual size, as wide as the window, whole pages |
| Ctrl+R, Ctrl+L | turn the pages right, left |
| F9 | the contents list, if the file has one |
| Ctrl+F, then F3 and Shift+F3 | find: capitals and accents do not matter |
| drag, double click, triple click | mark text, a word, a line; Shift+click marks up to there |
| Ctrl+C | copy it |
| the middle button | drag the paper |
| Alt+Left | back to where a link, the contents or a page number led from |

A link inside the file goes there. A link to the web shows its address first and opens
it in NetSurf only when you say so. Links to files and programs are never opened.

The page, size and turn of the last 60 files are kept in `~/.config/pdfview/places`,
with the files' names. Passwords are not kept.

## What it does not do

- Filling in forms, notes, signatures, printing. JavaScript in a file is never run: it is
  not in the program.
- Copying more than 4096 bytes at once: LeptOS's clipboard holds no more (255 bytes
  before libgfx 2.7). The reader says when it had to cut.
- Finding or copying text in scans: they are only pictures.
- Fonts that a file uses but does not contain are replaced: Latin, Greek and Cyrillic ones by
  look-alikes, Chinese, Japanese and Korean ones by one plain font. For other scripts there is
  none (MuPDF's fonts for them are 38 MB), so such letters can be missing.
- A file cut short in the middle, by a broken download, may not open at all.

## How it works

MuPDF works on a thread of its own (`engine.c`): it draws pages in tiles of 512 pixels, those
in view first, and gives up what has scrolled away. So the window never waits, not even for a page that
takes forever. It keeps up to 48 MB of fonts and pictures, and 32 tiles of 1 MB or as many as the
window needs.

## Tests

On LeptOS itself, the engine built there and the PC's give the same checksums of pictures and text
for 38 documents; the window has not been tried there. `./build.sh tests`, then `test/run_host_tests.sh` (a
minute or two) run LeptOS programs in the devkit's simulator:

- the engine built for LeptOS and for the PC print the same checksums of pictures and text for
  good, locked, damaged and very large files, and the tiles match the page drawn whole. (On
  pages turned on their side, pictures may lie one pixel off.) On the PC it runs with
  the address and undefined behaviour checks
- the window itself is used through `../vnc`: keys, mouse, search, marking and copying,
  links, passwords, a page that never finishes, the place remembered

The test files are made by `test/mkpdf.py`. Put more into `~/.cache/leptos-pdfview-tests/pdf`
and `run_host_tests.sh drawmore` tries them too.

## Licences

MuPDF is AGPL-3.0, so the pack is too: `COPYING` in the pack, and the source is this folder and
the MuPDF release that `build.sh` names. The parts inside MuPDF have their own (`COPYING.parts`).
This folder's own files are MIT (`LICENSE`).

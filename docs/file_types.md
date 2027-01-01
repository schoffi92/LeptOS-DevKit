# File types: opening a file in its app

You can double-click a document in **Files** or on the desktop, or select
it and press Enter. Either way it opens in the app made for that kind of
file: a web page in NetSurf, a book in the EPUB reader, a sound in `play`.
Each app's pack says which files it opens. There is no central table, so
installing a pack adds its file types and removing it takes them away.

## Opening a file

| Where | What |
|---|---|
| Files | Enter or a double-click on a file opens it. Right-click → **Open** does the same, and **Open with...** always asks which app to use |
| Desktop | a double-click on a file icon (folders still open in Files) |
| Shell | `open <file>` |

```
open page.html                 # in its app, asking first if several apps take .html
open -n page.html              # print what would run (or which apps it would ask about)
open --choose page.html        # always ask, even if a choice is remembered
open --with links page.html    # in that app
open /usr/share                # a folder: in Files
```

Exit status: what `applaunch` returned (0: the app started), 1 if you
cancelled the dialog, 2 for a usage error or a missing file, and 3 if no
installed app opens that kind of file.

## When several apps open the same type

`.html` opens in NetSurf and Links, `.md` in Markdown Editor and Edit, and
`.png` in Image Viewer and NetSurf.
The first time you open such a file, the **Open With** dialog lists the
apps. Pick one with Up/Down. Tick **Always use this app for .html files**
(Tab, then Space) and press OK, and the choice is remembered: those files
then open without asking. To choose again, use **Open with...** in the
Files menu or run `open --choose`.

Choices are per user, one line per extension, in `~/.config/filetypes`:

```
# The app each kind of file opens in (set by "Always use this app").
.html netsurf
.md mdedit
```

You can edit the file by hand. A remembered app whose pack has since been
removed is ignored, and `open` asks again.

## Declaring file types in a pack

In the pack's `manifest.json`, list extensions with their dot. Letter case
is ignored, so `.JPG` matches too:

```json
"entry": { "exec": "bin/netsurf", "args": [] },
"file_arg": "url",
"file_types": [".html", ".htm", ".xhtml", ".png", ".jpg", ".jpeg", ".gif", ".bmp"],
```

`open` runs `applaunch <app> <file>`, so the app gets the file as its last
argument. The manifest's entry, type and `terminal` setting apply as for
any launch. Two related fields:

- `"file_arg": "url"` gives the app `file:///the/path` rather than the
  path, percent-encoded so names with spaces or `#` survive. NetSurf needs
  this: its command line takes only URLs.
- `entry.default_args` holds a sample document. The app gets it only when
  `applaunch` is given no arguments, so a file you open replaces it, and
  the sample never comes first.

| Pack | Opens |
|---|---|
| NetSurf | `.html .htm .xhtml .png .jpg .jpeg .gif .bmp` |
| Links | `.html .htm` |
| EPUB Reader | `.epub` |
| Image Viewer | `.png .jpg .jpeg .jpe .gif .bmp .tga .ppm .pgm .pnm .pbm .webp` |
| Documents | `.docx .odt` |
| Spreadsheet | `.xlsx .ods .csv .tsv` |
| Mail | `.eml` |
| Calendar | `.ics` |
| Contacts | `.vcf` |
| Archives | `.zip .tar .tgz .gz` |
| Jukebox | `.mp3 .flac .ogg .oga .wav .m3u .m3u8` |
| Video Player | `.mkv .webm .mp4 .m4v .mov .avi .mpg .mpeg .ts .ogv .flv .wmv .3gp` |
| Markdown Editor | `.md .markdown` |
| Edit | `.txt .md .lua .c .h .json .xml .ui .css .conf .ini .cfg .log .csv .sh .desktop .py .js .mk .yml .yaml .toml .po .pot` |
| play | `.wav .mp3 .flac .ogg .oga` (in a Terminal window: closing it stops the sound) |

## How it works

`/bin/open` (`src/user/apps/open/open.c`) does the following:

0. A few types belong to base programs, not packs: `.lpatch` (a system
   patch) opens in `/bin/sysupdate`, the System Update window
   (`docs/patching.md`). `--with` skips this.
1. It asks regd for the installed packs (`REG_LIST`) and reads each pack's
   `<mount>/manifest.json`. It can't just list `/apps`, because each pack
   is a mount, and a mount point doesn't appear in its parent's listing.
2. It keeps the packs whose `file_types` include the file's extension.
3. With one candidate, that app opens the file. With several, the user's
   remembered choice opens it, or else the dialog asks.
4. The dialog is a Qt Designer form generated in memory and shown by
   `/bin/formdlg` through `gfx_form`. See `form_dialog.md`.

`open` starts `/bin/applaunch` and `/bin/filer` by their full paths,
because Files starts programs without an environment, so there is no
`PATH` to search.

Files has to tell documents from programs. Its Enter key runs a program
but opens a document. Inside a pack, packfs used to serve every file as
`0555`, so every file looked like a program. packfs now takes each file's
mode from the manifest's `files` list and drops the write bits: a program
declared `0755` is served as `0555`, and a document declared `0644` as
`0444`. The `packtest` boot check verifies this on Doom's pack.

The boot tests (`src/packs/tests/tests.list`) have these lines, with `open -n`.
They show that a `.jpg` would ask between Image Viewer and NetSurf, that
`.html` would ask between Links and NetSurf, that a file with no
extension finds no app, and that a `.lpatch` goes to `/bin/sysupdate`.

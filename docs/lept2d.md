# Drawing pages: liblept2d, libtextlayout and libpdfout

Three libraries of our own under the office apps, usable by any C program.
`liblept2d.so` draws: lines, curves, areas, pictures and letters with smooth
edges, through any transform. `libtextlayout.so` sets paragraphs into lines
and draws them with it. `libpdfout.so` writes what is drawn as a PDF file.
Their headers, `lept2d.h`, `textlayout.h` and `pdfout.h`, are the reference;
this page explains how they work and why.

    #include <lept2d.h>                 /* pkg-config: leptos-lept2d, leptos-textlayout */
    #include <textlayout.h>

    L2dSurface *s = l2d_surface_new(400, 300);
    l2d_surface_fill(s, 0xFFFFFFFF);
    L2dCanvas *c = l2d_canvas_new(s);

    TlFonts *fonts = tl_fonts_system();
    TlStyle body = { .family = "DejaVu Serif", .size = 14, .color = 0xFF000000, .lang = "en" };
    TlText *t = tl_new(fonts, &body);
    tl_add(t, "Some text, long enough for several lines.", NULL);
    tl_layout(t, &(TlFormat){ .align = TL_JUSTIFY }, 360);
    tl_draw(t, c, 20, 20, 0, -1);

To see it in a window, draw into its pixels: `l2d_surface_wrap(win.pixels,
win.width, win.height, win.width)`.

## liblept2d

**The canvas** keeps a transform, a clip, an alpha and a blend mode;
`l2d_save` and `l2d_restore` keep and bring back all four. It draws into a
*surface* (premultiplied 0xAARRGGBB pixels), or passes each call on to a
*device* (`l2d_canvas_device`): the same code that draws a page on the screen
can then write it into a PDF, as text and lines, not as a picture.

**Coverage.** Every shape becomes an area, and every area is drawn the same
way (`raster.c`): for each pixel, the part of it that is inside is worked out
exactly, from the edges that cross it, in whole numbers of 1/256 pixel. A
rectangle from 10.5 to 11.5 covers two pixels by half, not one or none of
them. Curves become lines no further than 1/40 pixel from them.

**Strokes** (`stroke.c`) become areas too: a rectangle for each straight
piece, and a polygon for each corner and end. Laid over each other and filled
as non-zero, they are one area, so a transparent stroke has no darker joints.

**Letters** are the font's outlines (FreeType reads them; TrueType, OpenType
and Type 1), without hinting: a page looks the same at every zoom, only
larger. Upright letters up to 64 pixels come from a cache of 2 MiB, on whole
rows and quarters of a column.

**Pictures** are drawn through the transform, between the pixels when made
larger, as the mean of the pixels when made smaller.

**Threads.** An area of 40 000 pixels or more is shared between the
processors, in bands of 64 rows. The bands are the same whatever the number
of threads, so the picture is too, to the last bit. A canvas belongs to one
thread at a time; several threads may each have one, and share fonts.

## libtextlayout

A `TlText` is a paragraph, or several: `tl_add` adds text in a style,
`tl_add_object` a picture between the words. `tl_layout` sets it to a width,
and may be called again with another.

- **Where a line may be broken** follows Unicode's UAX #14: after spaces and
  hyphens, between East Asian characters, but not before a closing bracket,
  not inside `$5.00`, not at a no-break space. A part that is too long for a
  line is cut anywhere.
- **Hyphenation** (a style's `lang`: `en`, `hu`, `de`) uses TeX's patterns,
  in `/usr/share/hyph`. A word is divided only when it does not fit.
- **Alignment:** left, right, centred, justified; indents; tab stops (left,
  right, centred, on the decimal point) with leaders; line height as a
  factor, at least, or exactly.
- **Fonts:** those of `/usr/share/font` and of the installed packs. A family
  that is not there is replaced by one like it, first by one whose letters
  are as wide (Arial by Liberation Sans, Times New Roman by Liberation Serif,
  Courier New by Liberation Mono, Calibri by Carlito, Cambria by Caladea:
  the office packs bring them), else by DejaVu Sans, Serif or Sans Mono. A
  character the font has not got comes from one that has it. A missing bold
  or italic is made up.
- **The way back:** `tl_hit` gives the character at a place, `tl_caret` the
  place of a character, `tl_boxes` the boxes of a selection, `tl_link_at` the
  link.

Text runs left to right. Not done: Arabic, Hebrew and Indic scripts (letters
that change with their neighbours, right-to-left), Thai line breaks (they
need a dictionary), ligatures.

## libpdfout

Each page of a PDF is a canvas; whatever draws on the screen draws on it too:

    PdfOut *pdf = pdf_create("page.pdf");
    tl_draw(t, pdf_page(pdf, PDF_A4_WIDTH, PDF_A4_HEIGHT), 72, 72, 0, -1);
    if (pdf_finish(pdf) != 0)
        ...                             /* not written: the file is gone again */

- **Text stays text**: it can be found, copied and read aloud. A hyphen that
  the layout added is marked as one, so a copied word is whole again.
- **Fonts go along**, TrueType ones with the letters used only (a page in
  DejaVu Serif: about 15 KB instead of 380). OpenType fonts with CFF outlines
  go whole; letters of other fonts (Type 1) are written as areas, which look
  the same but are no text.
- **Pictures** are compressed without loss; photographs as JPEG, quality 90.
  The same picture drawn twice is in the file once.
- Links (`l2d_link`), also to a place of the same file: `"#name"`, where
  `pdf_anchor(pdf, "name", page, y)` put it.
- A contents list (`pdf_outline`), title, author and language (`pdf_info`).
- A gradient's stops keep their colours, but one transparency for all.

## Files

| Where | What |
|---|---|
| `src/user/lib/lept2d/` | `path.c`, `stroke.c`, `raster.c`, `canvas.c`, `font.c`, `pool.c` |
| `src/user/lib/textlayout/` | `fonts.c`, `breaks.c`, `hyphen.c`, `layout.c` |
| `src/user/lib/pdfout/` | `file.c`, `page.c`, `pdffont.c` |
| `src/user/mk/lept2d.mk` | how they are built |
| `src/user/apps/lept2dtest/` | the test: known areas, line breaks, places, and three scenes by checksum (`-w` writes them as pictures) |
| `src/user/apps/pdfouttest/` | a PDF written and taken apart again |
| `/usr/share/hyph` | the patterns (`third_party/hyph-utf8`, unmodified) |

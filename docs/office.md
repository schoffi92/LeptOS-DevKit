# Office documents

LeptOS reads the two common formats of text documents, DOCX (Word) and ODT
(LibreOffice), shows them page by page and turns them into PDF files.

- **Documents** (`docview`, a pack) is the program. Files opens `.docx` and
  `.odt` files with it.
- **`liboffice.so`** does the work, and is there for other programs:
  `doc.h` (documents) and `officefile.h` (the archives and XML inside
  every office file); pkg-config name `leptos-office`.

It draws with `liblept2d.so`, sets paragraphs with `libtextlayout.so` and
writes PDF files with `libpdfout.so` (`docs/lept2d.md`).

## The program

| Keys | |
|---|---|
| Ctrl+O, Ctrl+E | open; export as PDF |
| Ctrl+P | print (`printing.md`) |
| Ctrl+F, F3, Shift+F3 | find; the next one, the one before |
| Ctrl+C, Ctrl+A | copy the selection (to 4096 bytes, the clipboard's limit); select all |
| Ctrl and +, -, 0 or the wheel | zoom in, out, 100% |
| Ctrl+1, Ctrl+2 | fit the width, the whole page |
| Space, Page Up/Down, Home, End, Ctrl+Page Up/Down, Ctrl+G | move |
| F9 | the contents: the document's headings, at the left |

A link is followed with a click: inside the document at once, to the web
after a question. The last eight files are in `~/.config/docview`.

Without a window:

```
/apps/docview/bin/docview --pdf letter.docx letter.pdf
/apps/docview/bin/docview --text letter.odt
```

## What is shown

Paragraph and character styles with everything they inherit, theme fonts and
colours, lists with their numbers, tables (merged cells, borders, shading,
table styles, header rows repeated on each page, columns as wide as their
text needs), pictures (PNG, JPEG, GIF, BMP, WebP) in the line or with the
text running around them, page sizes and margins per section, headers and
footers with page numbers, footnotes, tab stops, drop caps, links, tables of
contents as they were saved, tracked changes as if accepted. Text is
hyphenated where the document asks for it (English, Hungarian, German).

Not shown, or not as the writer's program would:

- several columns are set as one;
- fonts inside the document are not used; pictures in the EMF, WMF and SVG
  formats, charts and drawings are a grey box, or left out;
- the text of text boxes and drawn shapes comes after the paragraph they
  belong to;
- formulas are their plain text; comments are left out;
- right-to-left writing and the shaping of Arabic and Indic scripts;
- old `.doc` files and files with a password are refused.

Line and page breaks are usually, not always, where the writer's program
has them.

## HTML

`doc_from_html` sets HTML as mails have it on one long page as wide as asked
(the Mail program uses it). It knows the text elements, lists, quotes,
links, pictures, tables in tables (most mails are laid out with them), the
`style` attribute's colours, fonts, sizes, alignment, borders, paddings,
margins and widths, and the old attributes (`bgcolor`, `align`, `width`...).

Not read: `<style>` sheets and classes, scripts, forms, background pictures,
floats and anything placed freely. The library fetches nothing: each
picture's address is given to the caller, who answers with the file or not;
`doc_remote` tells how many on the net are missing.

## Fonts

A document names its fonts, and few of them are free. The Documents pack
has free fonts of the same widths, so that lines break at the same words:

| The document says | It gets |
|---|---|
| Arial, Helvetica | Liberation Sans |
| Times New Roman, Times | Liberation Serif |
| Courier New, Courier | Liberation Mono |
| Calibri | Carlito |
| Cambria | Caladea |
| anything else that is not installed | one of these, by its name ("Mono", "Serif"), else Liberation Sans |

Letters a font does not have come from DejaVu Sans. Fonts in
`/usr/share/font` and in any pack's `share/font` are found by name.

## The library

```c
#include <doc.h>

char why[200];
OfDoc *d = doc_open("letter.docx", why, sizeof why);
if (!d || doc_layout(d, tl_fonts_system()) != 0)
    return 1;
for (int i = 0; i < doc_pages(d); i++)
    doc_draw(d, i, canvas);             /* each on a canvas of its own */
doc_export_pdf(d, "letter.pdf");
doc_close(d);
```

Units are points (1/72 inch) from the page's top left corner. A place in the
text is a byte offset in `doc_text`; `doc_hit` finds the one under the
pointer, `doc_boxes` the rectangles of a selection, `doc_find` a word,
`doc_page_of` the page.

```sh
leptos-cc -o letter letter.c $(leptos-pkg-config --cflags --libs leptos-office)
```

A document is somebody else's file: sizes, numbers and nesting in it are
held within limits (`doc_sane` in `src/user/lib/office/doc.c`; 20000 pages
and 192 MB of text and tables at most, more is refused as too large), and the XML reader refuses entities that grow. A damaged file is
either refused, with a reason, or shown as far as it makes sense.

## The sources

| File in `src/user/lib/office` | |
|---|---|
| `zipfile.c`, `xmltree.c` | archives, read and written; an XML file as a tree, on expat |
| `model.h` | a document in memory: sections, paragraphs, runs, tables |
| `docx.c`, `odt.c` | the two formats, read into that |
| `doc.c` | opening, memory, numbering, limits |
| `pages.c` | set into pages; drawing, finding, PDF |

`officetest` and `docview --test` run at boot. To change the look of a
document that is shown wrongly, start in `docx.c` or `odt.c` when a property
is not read, and in `pages.c` when it is read but placed wrongly.

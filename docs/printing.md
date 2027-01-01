# Printing

LeptOS prints on network printers that speak **IPP** (Internet Printing
Protocol, RFC 8010 and 8011) without a driver: *IPP Everywhere*, *AirPrint*
and *Mopria* printers, which is nearly every one sold since about 2012.
Printers on USB or with a parallel port, and older ones that want their
maker's driver, do not work, except through a computer that shares them by
IPP (CUPS does).

## For the user

**Settings > Printers** (`printset`): *Add...* lists the printers that answer
on this network; another one's address can be typed (`192.168.1.20`,
`ipp://host:631/ipp/print`). The first in the list is the usual one. A test
page shows the colours, the sizes of letters, and how near the paper's edge
the printer can go. Below are the jobs of the last week, which can be
cancelled.

**Print** (Ctrl+P) is in Documents, Spreadsheet and Editor: the printer or a
PDF file, all pages, this one or a range, copies, the paper, one or both
sides, without colour. What the printer cannot do cannot be chosen. A page
larger than the paper is made smaller, one that lies across is turned.

A job is on its way as soon as the dialog closes, and the program may end. A
notification says how it went, also when the printer wants something ("out
of paper"). A printer that is off or busy is tried again every 30 seconds
until the job is cancelled. One that falls silent with part of the document
is not (it may have printed pages of it): the job has failed.

In the shell: `lp`, in `commands.md`.

## How it works

```
program --libprint--> ~/.local/share/print/ID.job, ID.dat --printd--> printer
                                                (IPP over HTTP, libcurl)
```

- **Finding** (`find.c`): a multicast DNS question (RFC 6762) for `_ipp._tcp`
  and `_ipps._tcp` to 224.0.0.251, from an ordinary port, so the answers come
  straight back. They carry the name, the address, the model and the place.
  Printers behind a router do not hear it: type their address.
- **Asking** (`ask.c`): *Get-Printer-Attributes*: the formats, papers, sides,
  resolutions it takes, and what troubles it.
- **Pages** (`job.c`, `raster.c`): drawn on a `liblept2d` canvas. If the
  printer takes PDF the job is one, written by `libpdfout`; else pixels at the
  printer's resolution: PWG raster, or Apple's URF for AirPrint printers. The
  back of a sheet is turned the way the printer says it wants it.
- **The queue**: files in a folder only its user can read. `ID.job` says what
  is to be printed where, `ID.dat` is the document, `ID.state` how it stands,
  `ID.sent` the printer's number for it, so that a restart does not print
  twice, `ID.cancel` the wish to stop.
- **`printd`** is started with the session (`/etc/session`). It sends one job
  at a time to each printer, follows it (*Get-Job-Attributes*), and forgets it
  after a week. If the printer's address has changed, it is looked for by its
  name.

`ipps://` is IPP over TLS and is preferred when a printer has both. Printers
make their own certificates, which nobody vouches for: they are accepted from
addresses of the local network only, elsewhere the certificate must be good.

## libprint

```c
#include <print.h>          /* pkg-config: leptos-print */

static int draw(void *data, PrintJob *j)
{
    L2dCanvas *c = print_page(j, PDF_A4_WIDTH, PDF_A4_HEIGHT);
    if (!c) return -1;
    l2d_fill_rect(c, 72, 72, 144, 72, 0xFF2060A0);      /* points: 1/72 inch */
    return 0;
}

PrintDocument d = { .title = "A letter", .pages = 1, .draw = draw };
print_document(window, &d);     /* 1: printed, 0: cancelled, -1: failed */
```

`print_document` does it all: the dialog, the job, the messages. `draw`
gives every page in order; those the user does not want get a canvas on which
nothing happens. Without a window: `print_printers`, `print_ask`,
`print_begin`, `print_page`, `print_end`. `print_paper` tells the paper's size
to a document that has none of its own, `print_send_file` prints a PDF or
JPEG file as it is. All of it is explained in `print.h`.

From a script or a Lua program: `lp --dialog -t TITLE FILE`, as Editor does.

## Tests

`printtest` (in the tests pack, at boot) plays a printer on 127.0.0.1: it is
found, asked, gets jobs as PDF, PWG raster and URF whose pixels are read
back, is busy, out of paper, switched off, and gives a job up; damaged
answers are fed to both parsers. `printset --test` tries the window.
`PRINT_DEBUG=1` in the environment shows the HTTP conversation.

## What it does not do

- No printer that needs a driver, no USB printers.
- No passwords: a printer that wants one refuses the job.
- No staples, trays or quality: the printer's usual ones.
- The queue is the user's: a job waits for the next login if its user logs
  out before it is sent.
- It was tried with printers made of software, not yet with a real one.

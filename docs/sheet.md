# Spreadsheets: libsheet.so

`libsheet.so` (`src/user/lib/sheet`, `sheet.h`) is a spreadsheet without a
window: sheets of 1 048 576 rows and 16 384 columns, formulas with 223
functions, formats, styles, undo, sorting, series, charts, and XLSX, ODS
and CSV files. The program **Spreadsheet** is built on it.

```c
#include <sheet.h>

ShBook *b = sh_new();
ShSheet *s = sh_sheet(b, 0);
sh_enter(s, 0, 0, "12");                /* as if typed into A1 */
sh_enter(s, 1, 0, "=A1*2");             /* A2 */
char t[SH_SHOWN];
sh_shown(s, 1, 0, t, sizeof t, NULL);   /* "24" */
sh_undo(b);
sh_free(b);
```

Link with `-lsheet` (pkg-config: `leptos-sheet`). A book is one thread's
at a time. Rows and columns count from 0.

A formula may have brackets 200 deep and 1500 operators in a row, and is
evaluated by functions that call themselves: give the program a main stack
of 1 MB or more (`const size_t posix_stack_size = 4u << 20;`).

## What is typed

`sh_enter` takes what a user types; `sh_input` gives it back for editing.

| Typed | It is |
|---|---|
| `=A1+1` | a formula; `sh_enter_why` says what is wrong with a bad one, and the cell stays as it was |
| `{=SUM(LEN(A1:A9))}` | an array formula: value by value everywhere. In arguments that take ranges, as SUMPRODUCT's, this happens without the brackets |
| `1,234.5`, `50%`, `$12`, `2027-03-15`, `13:45` | a number, and the cell gets the format, if it has none |
| `TRUE`, `FALSE` | the logical values |
| `'007` | text, whatever it looks like. So is all in a cell with the format `@` |
| anything else | text |

`sh_set_locale` chooses the language of numbers and dates: `en`, `hu`,
`de`, `fr`. Where the decimal sign is a comma, a formula's arguments are
separated by `;`. The functions' names are the English ones in all of them.

## Formulas

Operators, from what binds most: `:`, `%`, `-` (sign), `^`, `*` `/`,
`+` `-`, `&`, and the comparisons. As in Excel `-2^2` is 4 and `2^3^2` 64.

References: `A1`, `$A$1`, `A1:B9`, `A:C`, `3:5`, `Sheet2!A1`,
`'My sheet'!A1:B2`, and names (`sh_name_set`).

Of a range where one value is wanted, the one in the formula's own row or
column counts. Text that reads as a number counts as one in `"3"+1`, but
not when a function goes through a range. Text is compared without regard
to capitals.

Errors: `#DIV/0!`, `#VALUE!`, `#REF!` (a cell that is gone), `#NAME?` (a
function or name nobody knows), `#NUM!`, `#N/A`, `#NULL!`, and `#CIRC!`: the
cell needs its own result.

`sh_function(i, &args, &about)` lists the functions with a line about each.
They follow Excel; differences:

- `CEILING` and `FLOOR` with signs that differ round as Excel 2010 does.
- Results of several values are not spilled into the cells beside.
- `SUBTOTAL` passes over other `SUBTOTAL`s in its range and over rows a
  filter hides; its codes from 101 on pass over rows hidden by hand too.

A formula in a file with functions we do not know keeps its text and gives
`#NAME?`.

## Recalculation

Each range a formula names knows who listens to it, so a change calculates
only what depends on it: 40 000 formulas in a chain take well under a
second. `sh_hold(b, 1)` puts that off while much is changed. `RAND`,
`RANDBETWEEN`, `NOW`, `TODAY`, `OFFSET`, `INDIRECT` and `SUBTOTAL` are
calculated at every change.

## Undo

Every call is one step; those between `sh_begin` and `sh_end` are one
together. The last 200 steps are kept.

## XLSX and ODS

```c
char why[200];
ShBook *b = sh_open("a.xlsx", "en", why, sizeof why);
if (sh_lost(b) & SH_LOST_PICTURES) ...  /* saving would lose them */
sh_save(b, "a.ods", why, sizeof why);   /* by the name's end */
```

`sh_open` looks at what is in the file, not at its name. `sh_save` writes
beside the old file and puts the new one in its place when it is complete;
the file keeps its mode and owner.

Kept both ways: values, formulas with their results, array formulas, names,
styles, number formats, sizes, hidden rows, columns and sheets, merged
cells, frozen panes, the filter's range, paper, margins, header and footer,
rows repeated on every page, and charts (columns, bars, lines, areas, pie,
scatter).

Not kept: pictures, comments, conditional formats, checks of what may be
typed, pivot tables, macros, links, other kinds of charts, and looks that
change inside a cell's text, tables, print areas, protection and groups of
rows (`SH_LOST_TABLES`, `SH_LOST_OTHER`). `sh_lost` says which of them the opened file
had, so that a program can warn before it saves over it. The conditions of a
filter are not read either: hidden rows stay hidden.

A formula unknown here is written back as it was, with its last result.
Files with a password and old `.xls` files are refused with a message.

## CSV

`sh_read_csv` finds out the separator (`,` `;` tab `|`) and the character
set (UTF-8, UTF-16, else Windows-1250 or 1252 by the language). In a
language with a decimal comma, a comma between digits parts no cells when
another separator fits. `sh_write_csv` writes `;` there. `007`,
`+3612345` and what stands in quotes stay text. `sh_write_csv` writes the
cells as shown, in UTF-8.

## Files

| File | What |
|---|---|
| `text.c` | numbers, dates, formats: read and shown |
| `expr.c` | formulas read, written, moved |
| `book.c` | sheets, cells, styles, names, the journal |
| `calc.c` | what depends on what; the order of calculation |
| `eval.c`, `funcs.c`, `funcs2.c` | values, operators, functions |
| `edit.c` | rows and columns, copy, move, series, sort, find |
| `props.c` | paper, filter, charts, the book's font |
| `xlsx.c`, `ods.c`, `files.c` | XLSX and ODS files, with `liboffice.so`'s zip and XML |
| `csv.c` | CSV |

Test: `sheettest`, at every boot; `sheettest 'SUM(1,2)'` prints one
formula's result, `--dump FILE` all of a file as text, and
`--convert FROM TO` turns one kind into another.

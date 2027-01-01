# The form dialog: dialogs designed in Qt Designer

LeptOS has one standard dialog for forms — settings, options, "fill these in" —
so an app does not draw its own. You design the form in **Qt Designer**, save
the `.ui` file in your pack, and call one function. The system dialog
(`/bin/formdlg`) lays it out, handles the keyboard and mouse, opens the colour,
font and file dialogs for those fields, and gives back the values. If you pass
a values file, it also loads the form from it and saves the new values to it.

```lua
local r = gfx.form("/apps/myapp/share/myapp/settings.ui", home .. "/.config/myapp")
if r then print(r.size, r.theme) end      -- nil: the user pressed Cancel
```

## Designing a form

1. Install Designer (any OS; on Windows too):
   `pip install pyside6`, then run `pyside6-designer`.
2. **File ▸ New ▸ Dialog with Buttons Bottom** (or *Widget*).
3. Drop in the widgets from the table below, select the dialog and choose
   **Lay Out in a Form Layout** (or Grid / Vertically). Group boxes may have their
   own layout. You can also nest layouts.
4. **Name every field widget** (property `objectName`): the name is the key of
   its value — `size`, `theme`, `bg`. Use letters, digits, `_`, `-`, `.`.
5. Set defaults in the usual properties (`text`, `value`, `checked`,
   `currentIndex`) and limits (`minimum`, `maximum`, `singleStep`, `maxLength`).
6. For a colour, file or folder field, use a **QLineEdit** and add a dynamic
   property: in the Property Editor click **+ ▸ String**, name it `leptos`, set
   it to `color`, `open`, `save` or `folder`. For file fields you can add
   another dynamic string `filter` (e.g. `.txt,.md`).
7. Save the `.ui` into your pack and list it in the manifest's `files`.

`mkpack` checks every `*.ui` in a pack with the same code the dialog uses, so
a form LeptOS cannot show fails the build, with the file and line.

LeptOS lays the form out itself from the layout tree: Designer's pixel
positions and sizes, fonts and style sheets are ignored. A form with no layout
at all is shown as one column, top to bottom.

## Supported widgets

| Qt widget | Shown as | Value | Properties read |
|---|---|---|---|
| `QLineEdit` | a text box | the text | `text`, `maxLength` (≤ 255), `echoMode` = Password, `placeholderText` |
| `QLineEdit` + `leptos=color` | a colour swatch; opens the colour dialog | `rrggbb` | `text` (the default colour) |
| `QLineEdit` + `leptos=open` / `save` / `folder` | a path box + "…" button; opens the file dialog | the path | `text`, dynamic `filter` |
| `QSpinBox` | a number with − / + | the number | `minimum`, `maximum`, `singleStep`, `value` |
| `QCheckBox` | a checkbox | `1` / `0` | `text`, `checked` |
| `QComboBox` | a drop-down list | the chosen item's text | its items, `currentIndex` |
| `QComboBox` + `leptos=themes` | the installed themes (`/usr/share/theme`), by name, sorted | the chosen theme's codename (`retro`); the values file may give a codename or a name | — (no items needed: formdlg fills them; with no theme readable, the one item is Light) |
| `QComboBox` + `leptos=languages` | the installed languages (`/usr/share/system/lang`), by their own names | the chosen language's code (`hu_HU`) | — (no items needed, as above) |
| `QFontComboBox` | a font button; opens the font dialog | the font file's path | dynamic `filter`: the fonts the dialog offers (`.ttf` = TrueType only, no `.rfn`/`.rfn2` bitmap fonts) |
| `QSlider` | a track with its number | the number | `minimum`, `maximum`, `singleStep`, `value`, `orientation`, dynamic `color` (the track's `rrggbb`) |
| `QRadioButton` | a radio button: of those in one layout, one is on | `1` / `0` | `text`, `checked` |
| `QPlainTextEdit`, `QTextEdit` | text of many lines | the text (in a values file, newlines as `\n`, a backslash as `\\`) | `plainText`, `minimumSize` (height = lines shown) |
| `QProgressBar` | a bar with its percentage | the number (not saved) | `minimum`, `maximum`, `value` |
| `QTabWidget` | tabs, each page with its own layout | — | each page's `title`, `currentIndex` |
| `QListWidget` | a list box (scrolls) | the chosen item's text | its items, `currentRow`, `minimumSize` (height = rows shown) |
| `QListWidget` + dynamic `dir` | the files of that folder | the file's full path | `dir`, dynamic `filter` (`.rfn,.ttf`), `currentRow` |
| `QFrame` + `leptos=palette` | colour swatches; a click (or the arrows) sets the target | — (not saved or returned) | dynamic `target`, `colors`, `columns` |
| `QFrame` + `leptos=preview` | a colour swatch, or sample text in a font | — | dynamic `color`, `font`, `sample`, `size`; `minimumSize` |
| `QLabel` | text (in a form layout, the label of its row) | — | `text` |
| `QGroupBox` | a titled frame around its own layout | — | `title` |
| `Line` | a separator | — | — |
| `QPushButton` | a button; pressing it ends the dialog like OK | `1` for the button pressed, `0` for the others (in the result only, never saved) | `text`, `default` (Enter presses it) |
| `QLabel` (with `list`), `leptos=image`, `QLineEdit` (with `filters`) | live details, a picture, a search box: see [Live labels, images and search](#live-labels-images-and-search) | | |
| `QDialogButtonBox` | the buttons at the bottom | — | `standardButtons`: Ok or Save (or Yes); Cancel, Close or No. With no Ok, Save or Yes there is no OK button: the form's `QPushButton`s are its actions |

Layouts: `QFormLayout`, `QGridLayout` (with row/column spans), `QVBoxLayout`,
`QHBoxLayout`; spacers are allowed. `<tabstops>` (Designer: **Edit ▸ Edit Tab
Order**) sets the focus order; otherwise it is the order in the file.

Anything else — a `QTreeWidget`, a `QCalendarWidget`, custom widgets — is
an error that names the class and the line, rather than a silently
missing field.

### Forms with several actions

A dialog that does more than accept or cancel — the App Manager's Launch,
Install and Remove — puts a `QPushButton` per action in the form, and a
`QDialogButtonBox` with only **Close**. Any of the buttons ends the dialog;
the result holds every field as usual, and the button that was pressed has
the value `1`. Mark the most common action `default` (a checkbox in
Designer's Property Editor): Enter presses it, also from a list. The app
does the action and, if it wants to stay open, shows the form again, with
the current list.

### A form compiled into a program

A program can carry its form inside itself instead of reading a file from
`/usr/share/forms`. Put `<name>.ui` next to `<name>.c` in
`src/user/programs/<x>/` (or `apps/<x>/`); the build turns it into
`<name>_ui.c`, a C string called `<name>_ui` (`tools/ui2c.sh`), and
`<name>.c` does `#include "<name>_ui.c"`. The `.ui` stays the file you edit
in Designer.

The program fills in `{{key}}` placeholders by name before `gfx_form`
gets the text: `uf_fill(out, size, template, kv)` with `kv` = key, value,
key, value, …, NULL (`lib/uiform.h`). The order of the placeholders in the
file doesn't matter, so Designer can rearrange the widgets freely. Put
placeholders inside `<string>` values, where Designer leaves them alone. A
number Designer must parse, like a list's `currentRow`, can't hold one:
Designer would read it as 0 and save it that way. Set those through the
values file instead (`app=<the item's text>`). Values go in as they are, so
escape text for XML (`&` `<` `>` `"`).

`appman.ui` has `{{count}} installed…` in its summary, and its list has one
item whose text is `{{items}}`. appman puts every app there: for each app
it writes the title, then
`</string></property><property name="version"><string>1.0` and so on for
each detail, and between apps
`</string></property></item><item><property name="text"><string>`. Each
piece closes what is open and opens the next, so one placeholder becomes
many items, each with its own properties (see below).

### Live labels, images and search

Some widgets follow a list (`QListWidget`) as its selection changes. Each
has a dynamic property naming the list:

- **Label** (`QLabel`, dynamic `list`): its text may hold `{key}`s, filled
  from the selected item: `{text}` is the item's text, any other key one of
  the item's properties (`<property name="size"><string>7 KB</string>`). A
  key the item doesn't have shows as nothing. With `wordWrap` on, the label
  wraps in its width; give it a `minimumSize` height for the lines it needs
  (default: three).
- **Image** (`QFrame` or `QLabel`, dynamic `leptos=image`): `file` is a
  `.bmp` path (24- or 32-bit, uncompressed), scaled into the widget's
  `minimumSize`. With a `list` its `{key}`s are filled the same way:
  `/usr/share/icons/{name}.bmp`. A missing file leaves an empty frame.
- **Search** (`QLineEdit`, dynamic `filters`): the list shows only the
  items whose text contains what is typed, ignoring case; Up and Down in
  the search box move in the list, and Enter presses the default button.
  The selected item stays selected while it still shows. If nothing
  matches, the list's value is empty.

Single braces are the dialog's, double braces the program's: a template can
hold both, and `uf_fill` leaves `{key}` alone.

### Widgets that work with other fields

A palette and a preview do not have a value of their own: they name other
fields (by their `objectName`), and `formdlg` keeps them in step. A name that
does not exist, or names the wrong kind of field, is a load error.

- **Palette** (`QFrame`, dynamic `leptos=palette`): `target` is one colour
  field (`QLineEdit` + `leptos=color`), or three number fields
  (`QSpinBox`/`QSlider`) for red, green, blue: `r,g,b`. `colors` is up to 64
  `rrggbb` values separated by spaces (default: the 32 colours of the colour
  dialog); `columns` how many in a row (default 8).
- **Preview** (`QFrame`/`QWidget`, or a `QLabel` whose `text` is the sample,
  with dynamic `leptos=preview`): `color` names a colour source the same way
  (one colour field or `r,g,b`); `font` names a `QFontComboBox` or a
  `QListWidget` of font files. With only `color` it shows a swatch and its
  `#rrggbb`; with `font` it draws `sample` (lines split at newlines) in that
  font at `size` pixels (default 22), in the `color` if there is one.

The system colour dialog (`src/forms/colorpick.ui`) is a palette and three
sliders feeding a preview; the font dialog (`src/forms/fontpick.ui`) is a
folder list feeding a preview.

## Values

**The result** (always, on OK): every field as `name=value` lines.

**The values file** (optional): `name=value` lines, like the other settings
files. When the dialog opens, the values in it replace the form's defaults.
On OK the dialog writes the form's keys back, **keeping every other line**,
so an app can keep more settings in the same file. The file is written to a
temporary file and renamed over the old one, so it is never half-written.
Colour values may be written as `rrggbb`, `#rrggbb` or `0xrrggbb` and are saved
as `rrggbb`.

A line `<field>.filter=<suffixes>` in the values file (e.g. `font.filter=.ttf`)
replaces that field's `filter` for this showing: the files a folder list shows,
or the fonts a font field's dialog offers. It is read, never written back. The
font helpers use it to offer TrueType fonts only.

Cancel (or Esc, or the close box) changes nothing and returns nothing.

## Calling it

**Lua** (`gfx` module 1.1; declare `"gfx": "1.1"` in a lua-app manifest):

```lua
local r, err = gfx.form(ui [, valuesfile])
-- r: { name = "value", ... } (all strings), or nil if cancelled.
-- r = nil, err = message: the form could not be read (the dialog said why).
```

`ui` is a `.ui` file's path, or the XML text itself (a string starting with `<`).

**C** (`gfx.h`):

```c
char out[4096], size[16];
if (gfx_form("/apps/myapp/share/myapp/settings.ui", values_path, out, sizeof out) == 0 &&
    gfx_form_get(out, "size", size, sizeof size))
    ...
/* 0 = OK, 1 = cancelled, -2 = a bad form (the dialog said why), < 0 = error */
```

**From a shell**: `formdlg <form.ui> <resultfile> [valuesfile]` (exit code 0 OK,
1 Cancel, 2 bad form).

**Live, in a program's own window** (MGF, `mgf.h`): the same form built as
MGF widgets, with the program's handlers connected by name, Qt's way:

```c
static void on_save_clicked(MgfWidget *w, void *data) { ... }
static const MgfUiHandler handlers[] = { { "on_save_clicked", on_save_clicked }, { NULL, NULL } };

MgfUi *ui = mgf_ui_load(window, "/apps/myapp/share/myapp/main.ui");
mgf_ui_connect(ui, handlers, NULL);         /* on_<objectName>_<signal> */
mgf_ui_load_values(ui, settings_path);
char size[16];
mgf_ui_get(ui, "size", size, sizeof size);  /* the same text as formdlg's result */
```

`mgf_ui_dialog(owner, ui, flags, &form)` makes a dialog of it (OK and
Cancel from the button box; `mgf_dialog_run` returns 1 or 0), which is what
`formdlg` itself is. Each widget is named after its `objectName`
(`mgf_ui_widget`). A slot connected in Designer's signal/slot editor to the
form calls the handler of the slot's name; `accept()` and `reject()` end
the dialog.

## Looks

The dialog follows the user's theme (Appearance → Theme, saved as `theme=`
in `~/.config/appearance`; see [theme_format.md](theme_format.md)): its
widgets are MGF's, which take every colour and metric from the theme
through `src/user/lib/uitheme.c`, as the other system dialogs (message box,
input box, file dialog, properties, run-as) do. A theme whose `outline`
metric is 2 or more is drawn *outlined*: thick outlines, hard shadows, and
upper-case button labels if `uppercase` says so. Light and Dark draw it
flat. It follows a theme change while it is open. The window's title bar
is drawn by the display server; see [retro_theme.md](retro_theme.md).

## Keys

Tab / Shift-Tab move between fields and buttons, in the form's order;
Alt and a label's underlined letter (`&Name` in Designer) go to its field.
Text fields edit with the usual keys. Up / Down step a number; digits type
one, kept in range when you move on. Backspace or Delete on a font field
resets it to the default font (value ""). Space toggles a checkbox or opens
a choice's list. Enter or Space opens the dialog of a colour or font field
(a file field has its "..." button); Enter elsewhere presses a focused
button, and otherwise the default button (a `QPushButton` with `default`),
or OK, also from a text field or a list. Esc is Cancel.

In a list, Up / Down, Page Up / Page Down, Home / End move the selection (Tab
leaves it). In a palette the four arrows move between swatches, each one
applied at once. A slider takes Left / Right, Home / End, and the mouse
(click or drag).

## The XML LeptOS reads

`.ui` files are plain XML. LeptOS's parser (`src/user/lib/xml.c`) reads
elements, attributes in single or double quotes, self-closing tags, text,
comments, the `<?xml ...?>` line, and the entities `&lt; &gt; &amp; &quot;
&apos; &#N; &#xN;`. DOCTYPE and CDATA sections are not supported (Designer
writes neither).

## Example

The EPUB reader's Settings dialog is `src/packs/epubreader/settings.ui`: two group
boxes with form layouts (font and size; four colours) and Save / Cancel. The
reader calls `gfx.form` with its settings file
(`~/.config/epubreader/settings`) and applies what comes back. The `theme`
line in that file is the reader's own and is kept untouched by the dialog.

## System forms

LeptOS's own dialogs are forms too. They live in `src/forms/*.ui` and are
installed as `/usr/share/forms/<name>.ui`; the C helpers write the current
value to a temporary values file, show the form and read the result back.
To restyle one, open it in Designer, and keep its field names:

| Form | Helper (Lua) | Fields |
|---|---|---|
| `colorpick.ui` | `gfx_pick_color` (`gfx.pickcolor`) | `r g b` (0–255) |
| `fontpick.ui` | `gfx_pick_font_src`, `gfx_pick_font_src_filter`, `gfx_pick_font` (`gfx.pickfont([baked [, filter]])`) | `font` (a path) |
| `fontstyle.ui` | `gfx_pick_font_style`, `gfx_pick_font_style_filter` (`gfx.pickfontstyle`, with `style.filter`) | `family size bold italic coloron color` |
| `appearance.ui` | none: `/bin/appearance` (Settings > Appearance) | `theme desktop titlebar titletext lang font` |
| `display.ui` | none: `/bin/displayset` (Settings > Display) | `resolution lockAfter` |
| `input.ui` | none: `/bin/inputset` (Settings > Keyboard and Mouse) | `layout speed primary` |

Both font dialogs list every font in `/usr/share/font`: the `.ttf` TrueType
files and the `.rfn`/`.rfn2` bitmap fonts. An app that draws text with the
TrueType rasterizer (`gfx.loadfont`, `ttf.c`) cannot use a bitmap font, so it
asks for `.ttf` only: `gfx_pick_font_src_filter(".ttf", ...)`,
`gfx.pickfont(false, ".ttf")`, `{ filter = ".ttf" }` for the style dialog, or
a `filter` property on the form's `QFontComboBox`. The EPUB reader's settings
form does the last.

`gfx_pick_font` is for programs that cannot rasterize TrueType (the native
terminal): when the chosen font is a `.ttf` it runs `/bin/fontbake`, which
writes it as an RFN2 bitmap font for an 8x16 cell, and returns that file.
`fontbake <font.ttf> <pixels> <advance> <out.rfn2>` also works from a shell.

Because a form's colour and font fields open these dialogs, `formdlg` runs
itself nested: the colour form has no colour field and the font form no font
field, so it goes only one level deep.

## Where the code is

| | |
|---|---|
| `src/user/lib/xml.c` | the XML parser (no C library; also built into mkpack) |
| `src/user/lib/uiform.c` | `.ui` → form model: fields + layout tree, with the checks above |
| `src/user/lib/mgf/mgf_ui.c` | the form as MGF widgets: layout, LeptOS's own fields (colour, font, palette, preview, image, live labels, search), values and values files, handlers by name, the dialog |
| `src/user/apps/formdlg/formdlg.c` | the dialog program: `mgf_ui_dialog`, the result file |
| `src/forms/*.ui` | the system forms: colour, font, font style, appearance, display, input |
| `src/user/apps/fontbake/fontbake.c` | TrueType → RFN2, for `gfx_pick_font` |
| `src/user/lib/gfx.c` | `gfx_form`, `gfx_form_get`, and the colour / font / font-style helpers |
| `src/user/apps/lua/luagfx.c` | `gfx.form` |
| `tools/mkpack/mkpack.c` | the build-time check of `*.ui` files |

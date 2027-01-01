# MGF: LeptOS's widget toolkit

MGF, the Micro Graphical Framework, is LeptOS's own GUI toolkit:
windows full of widgets (buttons, fields, lists, trees, menus, tabs,
dialogs) laid out for you, drawn in the user's theme and font, with the
keyboard handling people expect. It is `/lib/libmgf.so`, on top of libgfx
(the window, drawing, the theme), with its header `mgf.h`. Lua programs
use the same widgets through `require "mgf"` ([lua_api.md](lua_api.md)).

Programs on it: Files (`src/user/apps/filer`), the Markdown editor
(`src/user/apps/mdedit`), Documents, Spreadsheet, Mail, Calendar,
Contacts, Games, the Software Center, the form dialog `formdlg` (every
`.ui` form, [form_dialog.md](form_dialog.md)), and the devkit's `c-mgf`
and `lua-mgf` templates.

- [A first program](#a-first-program)
- [Building](#building)
- [How it works](#how-it-works)
- [Reference](#reference)
- [Qt Designer forms](#qt-designer-forms)
- [A widget of your own](#a-widget-of-your-own)
- [Testing](#testing)
- [Porting a gfx program](#porting-a-gfx-program)
- [Limits](#limits)
- [Files](#files)

## A first program

```c
#include <mgf.h>

static MgfWidget *name;

static void on_greet(MgfWidget *w, void *data)
{
    char line[200];
    snprintf(line, sizeof line, "Hello, %s!", mgf_text(name));
    mgf_message(mgf_window_of(w), "info", "ok", line);
}

int main(int argc, char **argv)
{
    mgf_init(argc, argv);
    MgfWidget *win = mgf_window("Hello", 320, 140, MGF_RESIZABLE);
    MgfWidget *form = mgf_form(win);                 /* labels left, fields right */
    name = mgf_lineedit(form, "");
    mgf_form_row(form, "&Name:", name);
    MgfWidget *greet = mgf_button(form, "&Greet");
    mgf_button_set_default(greet, 1);                /* Enter presses it */
    mgf_on(greet, MGF_CLICKED, on_greet, NULL);
    return mgf_run();                                /* until the window closes */
}
```

Every MGF program has this shape: `mgf_init`, a window, widgets made
inside their parents, handlers connected to signals, then `mgf_run`. The
`&` in `&Name:` underlines the N: Alt+N goes to the field.

## Building

**In the LeptOS tree**, an app in `src/user/apps/<name>/` gets MGF's
header with an `app.mk` of one line (the library is linked by itself:
dynamic apps link every LeptOS library "as needed"):

```make
$(BUILD_DIR)/app/apps/<name>/%.o: APP_CFLAGS += $(MGF_CFLAGS)
```

**With the devkit**, `leptos-cc` finds `mgf.h` and links `libmgf.so`
when the program uses it; `pkg-config leptos-mgf` gives the flags to other
build systems. Start from a template:

    bin/lapp-new c-mgf notes "Notes"        # a notepad in C
    bin/lapp-new lua-mgf notes "Notes"      # the same in Lua

**In the simulator** (devkit `docs/simulator.md`), Lua apps on MGF run
as on LeptOS: its `/bin/lua` carries MGF.

## How it works

**Handles.** A widget is an `MgfWidget *`, made by a function that takes
its parent: `mgf_button(parent, "OK")`. The parent owns it:
`mgf_destroy(w)` destroys it and its children, and closing a window
(`mgf_close`, or its close box) destroys everything in it. Just before a
widget goes it emits `MGF_DESTROYED`, the place to free what you hung on
it (`mgf_set_user`).

A handler may destroy any widget, also its own, the one around it, or the
running dialog (which ends as if cancelled). The widget is off the screen
at once and `mgf_find`, `mgf_first_child` and `mgf_next_sibling` pass over
it; `MGF_DESTROYED` and the freeing come when the event is over.

**Signals.** `mgf_on(w, MGF_CLICKED, fn, data)` calls `fn(w, data)` each
time. Several handlers may listen to one signal; they run in the order
they were connected. A handler may disconnect itself or others
(`mgf_off`). The signals:

| Signal | When |
|---|---|
| `MGF_CLICKED` | a button was pressed and released over it (or Space / Enter on it) |
| `MGF_CHANGED` | its value changed: text, a check, a number, the current row, a page |
| `MGF_ACTIVATED` | Enter or a double click on an item (a list row, a tree leaf) |
| `MGF_CLOSE` | a window's close box; `mgf_cancel(w)` in the handler keeps it open |
| `MGF_RESIZED` | its size changed |
| `MGF_FOCUS_IN`, `MGF_FOCUS_OUT` | it got or lost the keyboard |
| `MGF_DESTROYED` | it is about to be destroyed |
| `MGF_SORTED` | a list's header was clicked (the list sorted itself) |
| `MGF_EXPANDING` | a tree item opens: fill in its children now |
| `MGF_CONTEXT` | a context menu is asked for: a right click, the Menu key, Shift+F10 |
| `MGF_SIGNAL_USER` + n | your own, sent with `mgf_emit` |

`MGF_CONTEXT` goes to the widget under the pointer (the focused one, for
a key), or to the nearest parent that listens; `mgf_context_pos` says
where, and a right click in a list makes the row under it current first:

```c
static void on_context(MgfWidget *list, void *data)
{
    int x, y;
    mgf_context_pos(list, &x, &y);
    int row = mgf_list_row_at(list, x, y);   /* -1: below the rows */
    mgf_menu_popup(row >= 0 ? item_menu : folder_menu, list, x, y);
}
```

**Layout.** Containers place their children; nothing has coordinates of
its own unless you set them. A `vbox` stacks its children, an `hbox` puts
them side by side, a `grid` puts each in a cell, a `form` makes rows of a
label and a field. Each child gets its preferred size (`mgf_size_hint`),
and the room left goes to those with a stretch (`mgf_set_stretch(w, 1)`).
Layout is lazy: it happens before the next paint, or when you call
`mgf_layout(window)` (do, before reading a geometry). A layout (or group
box) made in the window fills it, less the room of its bars: the menu bar
and tool bars dock at the top, the status bar at the bottom, by themselves
(`mgf_menubar(win)`, `mgf_toolbar(win)`, `mgf_statusbar(win)`).

**Painting** is lazy too: a change marks the widget (`mgf_update`), and
the loop repaints what was marked, once, then shows it. Popups (menus, a
combo box's list) are windows of their own.

**The keyboard.** A click gives a widget the focus if it takes it; Tab
and Shift+Tab go round them in the order they were made. An `&` in a
label, button, group, tab or menu title marks its letter: Alt and the
letter goes there (the letters are underlined while Alt is held). Enter
presses the window's default button (`mgf_button_set_default`), Esc its
cancel button. Keys a widget does not use go up to its parents, then to
the window's shortcuts (`mgf_shortcut(win, "Ctrl+S", fn, data)`) and the
menu bar's (an item's shortcut works while its menu is closed). F10 opens
the menu bar.

**The look.** Colours, outlines, the button style and the font come from
the user's theme and Appearance settings, and change while the program
runs when the user changes them. `mgf_color(MGF_COLOR_TEXT)` and the like
give a theme's colours to widgets of your own; `mgf_text_width` and
`mgf_text_height` measure in the user's font.

**The loop.** `mgf_run` handles input, timers and painting until every
window is closed or `mgf_quit(code)` is called, and returns the code. A
program with a loop of its own calls `mgf_process(timeout_ms)` instead,
which handles what came and returns 1 once it is time to stop.
`mgf_timer(ms, repeat, fn, data)` calls `fn(data)` after `ms`, once or
every `ms`.

**Dialogs.** `mgf_dialog(owner, title, w, h)` is a window that
`mgf_dialog_run` shows and waits on, the other windows taking no input,
until `mgf_dialog_done(dialog, result)`; then `mgf_close` it.
`mgf_dialog_buttons` adds OK and Cancel (done 1 and 0). The system's
dialogs wait for their answer: `mgf_message`, `mgf_input`,
`mgf_open_file`, `mgf_save_file`, `mgf_pick_folder`, `mgf_pick_color`,
`mgf_pick_font`.

**Translation.** MGF's own words (OK, Cancel, Yes, No) are in the user's
language. Your strings are yours to translate, with gettext, as any
LeptOS program does ([localization.md](localization.md)).

## Reference

`mgf.h` has a comment on each function; this is the map.

**Starting and running**

| | |
|---|---|
| `mgf_init(argc, argv)` | once, first |
| `mgf_window(title, w, h, flags)` | a window: `MGF_RESIZABLE` (maximise, resize), `MGF_DIALOG` (a close box only), `MGF_MODAL` with it (for a program that is a dialog of the one that started it, as `gfx_open_modal`) |
| `mgf_window_offscreen(w, h)` | a window never shown (tests, drawing into an image); `mgf_window_pixels` |
| `mgf_window_resize(win, w, h)` | a new size |
| `mgf_run()`, `mgf_quit(code)`, `mgf_process(ms)` | the loop |
| `mgf_close(win)` | close it now (no `MGF_CLOSE`: ask before, if there is unsaved work) |
| `mgf_timer(ms, repeat, fn, data)`, `mgf_timer_stop(id)` | timers |

**Every widget**

| | |
|---|---|
| `mgf_set_text`, `mgf_text` | its text: a label's, a button's, a field's, a window's title |
| `mgf_set_name`, `mgf_name`, `mgf_find(root, name)` | names, to find widgets by |
| `mgf_set_user`, `mgf_user` | a pointer of yours |
| `mgf_set_visible`, `mgf_visible`, `mgf_set_enabled`, `mgf_enabled` | shown, usable |
| `mgf_set_focus`, `mgf_focus(win)`, `mgf_focus_next` | the keyboard |
| `mgf_geometry`, `mgf_window_rect`, `mgf_set_geometry` | where (after `mgf_layout`) |
| `mgf_parent`, `mgf_first_child`, `mgf_next_sibling`, `mgf_window_of` | the tree |
| `mgf_update`, `mgf_update_rect` | paint it again |
| `mgf_destroy` | it and its children |

**Layouts**: `mgf_vbox`, `mgf_hbox`, `mgf_grid` (`mgf_grid_cell`,
`mgf_grid_col_stretch`, `mgf_grid_row_stretch`), `mgf_form`
(`mgf_form_row`), `mgf_spacer`; `mgf_set_spacing`, `mgf_set_margins`,
`mgf_set_stretch`, `mgf_set_align` (`MGF_ALIGN_FILL`, `_START`, `_CENTER`,
`_END`), `mgf_set_size_hint`.

**Controls**

| | |
|---|---|
| `mgf_label` | text; `mgf_label_set_buddy` (whose field Alt+letter goes to), `mgf_label_set_wrap` (word wrap, n lines) |
| `mgf_button` | `MGF_CLICKED`; `mgf_button_set_default`, `mgf_button_set_cancel` |
| `mgf_checkbox`, `mgf_radio` | `mgf_checked`, `mgf_set_checked`; radios in one parent: one is on |
| `mgf_groupbox(parent, title)` | a frame with a title, holding a layout |
| `mgf_image(parent, path)` | a picture (PNG, JPEG, ... : libimage); `mgf_image_set` |
| `mgf_stream(parent)` | a picture the program draws itself, again and again: a game, a film ([below](#pictures-that-move)) |
| `mgf_separator` | a line |
| `mgf_lineedit` | a line of text; `_set_password`, `_set_max`, `_set_placeholder`; `_set_room` for more than 1023 bytes |
| `mgf_textedit` | text of many lines: selection, clipboard, the wheel; `_set_readonly`, `_set_wrap` (long lines go on below), `_set_caret` |
| `mgf_spinbox`, `mgf_slider`, `mgf_progress` | numbers: `mgf_value`, `mgf_set_value`, `mgf_set_range`; `mgf_slider_set_color` |

**Lists**: `mgf_listbox` (one column) and `mgf_listview` (columns with a
header: click to sort, drag an edge to resize), both "lists":
`mgf_list_add_column`, `_add`, `_set_cell`, `_cell`, `_set_icon`,
`_set_data`, `_data`, `_remove`, `_clear`, `_count`, `_current`,
`_set_current`, `_set_multi`, `_selected`, `_select`, `_row_at`, `_sort`,
`_sort_column`; `mgf_list_set_strong` (rows written bold),
`mgf_list_set_icons` (icons for virtual rows); `mgf_list_set_virtual(list, rows, cell, data)` for rows
the program holds (millions: only those in view are asked for).
`mgf_compare_natural` sorts as people expect ("file2" before "file10",
capitals and accented letters beside the plain ones).
**Combo boxes**: `mgf_combobox`, `mgf_combo_add`, `_clear`, `_count`,
`_current`, `_set_current`.

**Trees**: `mgf_tree`; items are `MgfTreeItem *`: `mgf_tree_add(tree,
parent, text)`, `_remove`, `_clear`, `_text`, `_set_text`, `_set_data`,
`_data`, `_set_icon`, `_expand`, `_expanded`, `_set_expandable` (a folder
not read yet: fill it on `MGF_EXPANDING`, `mgf_tree_event_item`),
`_parent`, `_first_child`, `_next_sibling`, `_current`, `_set_current`,
`_sort`.

**The window's frame**

| | |
|---|---|
| `mgf_menubar(win)`, `mgf_menubar_add(bar, "&File", menu)` | the menu bar |
| `mgf_menu_new`, `mgf_menu_add(menu, "&Save", "Ctrl+S", fn, data)` | menus; `_add_submenu`, `_add_separator`; items: `mgf_menu_item_set_enabled`, `_set_checkable`, `_set_checked`, `_checked`, `_text` |
| `mgf_menu_popup(menu, w, x, y)` | a context menu (free it yourself: `mgf_menu_free`) |
| `mgf_toolbar`, `mgf_toolbar_add`, `_add_separator` | a row of buttons with icons |
| `mgf_statusbar`, `mgf_statusbar_message` | the line at the bottom |
| `mgf_tabs`, `mgf_tabs_add` (a page: a column), `_current`, `_set_current` | pages |
| `mgf_splitter(parent, flags)`, `_set_pos`, `_pos` | two panes and a bar to drag; hide one and the other takes it all |
| `mgf_scrollarea`, `_set_widget`, `_scroll_to`, `_offset` | a view on something bigger |
| `mgf_shortcut(win, "Ctrl+Shift+S", fn, data)` | a key anywhere in the window |

## Pictures that move

`mgf_stream` shows pixels the program holds, at any size:

```c
static uint32_t frame[320 * 200];               /* 0x00RRGGBB: B, G, R, unused in memory */

MgfWidget *view = mgf_stream(col);
mgf_set_stretch(view, 1);
mgf_stream_set_pixels(view, frame, 320, 200, 0);        /* 0: rows follow each other */
mgf_stream_set_scale(view, MGF_SCALE_KEEP);

static void tick(void *data) { draw(frame); mgf_stream_show(view); }
mgf_timer(28, 1, tick, NULL);
```

| `mgf_stream_set_scale` | |
|---|---|
| `MGF_SCALE_NONE` | its own size, in the middle; what does not fit is cut off |
| `MGF_SCALE_KEEP` | as big as it fits, proportions kept (at the start) |
| `MGF_SCALE_FILL` | over the whole widget |
| `\| MGF_SCALE_SHARP` | pixels keep their edges (pixel art, best at 2x, 3x...); without it they are smoothed |

- It is double buffered without a second buffer to manage: your pixels are
  the one being drawn, the window holds the one being seen, and
  `mgf_stream_show` brings the new frame over. MGF does not copy or free
  your pixels, so they must live as long as the widget shows them.
- A program that finishes frames elsewhere (a decoder's thread) keeps two
  buffers and gives the finished one with `mgf_stream_set_pixels`, in MGF's
  thread.
- `mgf_stream_set_border` colours the bars beside the picture (black);
  `mgf_stream_at` turns a click's place into the picture's pixel.
- The mouse and keys go on to the parent: put it in a widget of your own
  to get them.

A program without MGF has the same scaling in libgfx: `gfx_fit` and
`gfx_scale` (`gfx.h`). Doom's full screen uses them.

## Qt Designer forms

A `.ui` file made in Qt Designer becomes MGF widgets in a window of
yours, with its handlers found by name, as Qt's `connectSlotsByName`
does. Which widgets a form may hold: [form_dialog.md](form_dialog.md).

```c
static void on_save_clicked(MgfWidget *w, void *data) { ... }
static void on_size_valueChanged(MgfWidget *w, void *data) { ... }

static const MgfUiHandler handlers[] = {
    { "on_save_clicked", on_save_clicked },
    { "on_size_valueChanged", on_size_valueChanged },
    { NULL, NULL }
};

MgfUi *ui = mgf_ui_load(window, "/apps/myapp/share/myapp/main.ui");
if (!ui) { int line; fprintf(stderr, "%s (line %d)\n", mgf_ui_error(&line), line); }
mgf_ui_connect(ui, handlers, NULL);       /* on_<objectName>_<signal> */
MgfWidget *save = mgf_ui_widget(ui, "save");
```

- Handler names are `on_`, the widget's `objectName`, `_`, and a signal:
  Qt's (`clicked`, `toggled`, `valueChanged`, `textChanged`,
  `currentIndexChanged`, `returnPressed`, `itemActivated`...) or MGF's
  (`changed`, `activated`). A widget name may hold `_` (`font_size`); a
  signal never does.
- A slot connected in Designer's signal/slot editor calls the handler of
  the slot's name; `accept()` and `reject()` end a dialog.
- Values as text, the same as `formdlg` writes: `mgf_ui_get`,
  `mgf_ui_set`, `mgf_ui_values`; values files: `mgf_ui_load_values`,
  `mgf_ui_save_values` (other lines in the file are kept).
- `mgf_ui_dialog(owner, path, flags, &ui)` makes a dialog of a form, its
  button box's OK and Cancel ending it (`mgf_dialog_run`: 1 or 0); with
  `MGF_UI_BUTTONS_END` any push button ends it too.
- The form's text is translated in the domain set by the `.ui` (or
  "forms"), as `formdlg` does.

## A widget of your own

A class is an `MgfClass`: a name, the size of its private data, and
functions, any of which may be NULL:

```c
struct clock { int seconds; };

static void clock_paint(MgfWidget *w, MgfPainter *p)
{
    struct clock *c = mgf_priv(w);
    char t[16];
    snprintf(t, sizeof t, "%02d:%02d", c->seconds / 60, c->seconds % 60);
    mgf_paint_fill(p, 0, 0, mgf_paint_width(p), mgf_paint_height(p), mgf_color(MGF_COLOR_FIELD));
    mgf_paint_text(p, 4, 4, t, mgf_color(MGF_COLOR_TEXT));
}

static int clock_event(MgfWidget *w, const MgfEvent *ev)
{
    if (ev->type == MGF_EV_PRESS) { ((struct clock *)mgf_priv(w))->seconds = 0; mgf_update(w); return 1; }
    return 0;                               /* not used: to the parent */
}

static void clock_hint(MgfWidget *w, int *width, int *height)
{
    (void)w;
    *width = mgf_text_width("00:00") + 8;
    *height = mgf_text_height() + 8;
}

static const MgfClass clock_class = { "clock", sizeof(struct clock), NULL, NULL,
                                      clock_paint, clock_event, clock_hint, NULL, NULL };

MgfWidget *clock = mgf_widget_new(parent, &clock_class);
```

- **paint** draws in the widget's own coordinates, clipped to what is
  being painted: `mgf_paint_fill`, `_frame`, `_text`, `_button` (in the
  theme's style), `_rgba` (an image, scaled and blended), `_fade`.
  For more (fonts of your own, TrueType, pixels), draw with libgfx:
  `mgf_paint_gfx_begin` gives a `struct gfx_window` of the part being
  painted, and the offset to add; `mgf_paint_gfx_end` puts it back. The
  Markdown editor's preview draws this way.
- **event** gets `MGF_EV_PRESS`, `_RELEASE`, `_MOVE`, `_WHEEL`,
  `_ENTER`, `_LEAVE`, `_KEY`, `_FOCUS_IN`, `_FOCUS_OUT`, with the
  pointer in its coordinates, the buttons, the key (scancode, extended,
  the text it typed, the modifiers `MGF_MOD_*`). Return 1 if it was used;
  0 sends keys, the wheel and presses on to the parent. After a press
  the widget gets the moves and the release, wherever the pointer goes.
- `mgf_set_flags(w, MGF_FOCUSABLE, 1)` lets it take the keyboard.
- **size_hint** is what a layout gives it; **layout** places its
  children, if it has any; **init**, **destroy** and **text_changed**
  are called as their names say.

## Testing

A program on MGF can be tested without a screen: make its windows with
`mgf_window_offscreen`, feed them input as the display would
(`mgf_feed_mouse(win, kind, x, y, buttons, wheel)`, `mgf_feed_key(win,
scancode, extended, pressed, mods, text)`), paint with `mgf_repaint` and
look at `mgf_window_pixels`. `mgf_popup_top()` is the open menu or list,
to feed it in turn. MGF's own test, `mgftest` (`src/user/apps/mgftest`,
over 300 checks), runs this way in the boot tests; `mgfluatest.lua` does the
same for the Lua binding.

## Porting a gfx program

A libgfx program owns its loop: it waits for an event, works out what
was under the pointer, changes its state, and draws everything again. On
MGF the widgets do that part, and the program keeps only its own work.
Files and the Markdown editor were ported this way (each lost about half
its lines); the steps:

1. **Keep the work, drop the drawing.** Separate what the program does
   (Files: reading folders, copying, the trash; the editor: parsing
   Markdown) from how it draws and reads input. The first part stays as
   it is.
2. **Map each part of the screen to a widget.** A header or footer
   strip becomes a label or the status bar; a hand-drawn list with its
   scroll bar becomes a list view (`mgf_list_set_data` remembers which
   of your items a row is); a hand-drawn menu becomes an `MgfMenu`; a
   split pane, a splitter; a typed-in name, `mgf_input`; a text area, a
   text edit. MGF brings the keys and the mouse handling with them.
3. **Turn the event loop into handlers.** What a key or click did in the
   `switch` becomes a handler on the widget's signal (`MGF_ACTIVATED`
   for "Enter or a double click", `MGF_CONTEXT` for the right-click
   menu) or a window shortcut (`mgf_shortcut(win, "Del", ...)`). The
   loop itself becomes `mgf_run()`.
4. **What MGF has no widget for** becomes a class of your own (see
   above). If it drew with libgfx, its drawing code can stay as it was:
   call it between `mgf_paint_gfx_begin` and `_end`, adding the offset.
5. **Drop what MGF does for you**: the theme (and following its
   changes), the user's font and its scale, maximising and resizing,
   damage and `gfx_show`.
6. **Build it as a dynamic app** (`src/user/apps/<name>/` and its
   `app.mk`, above). A program that was in `src/user/programs/` moves:
   check `src/locale/<name>/POTFILES` and the docs for its old path.
7. **Look at the strings**: translations are found by the exact text, so
   keep the old texts (without `&`) unless you update the catalogs too.

Two things to mind:

- Signals fire while you change things: filling a list moves its
  current row, and `MGF_CHANGED` comes each time. Keep what you need
  before, or ignore signals while you fill (a flag), as Files and the
  editor do.
- `mgf_close` closes at once. Ask about unsaved work in the
  `MGF_CLOSE` handler (for the close box) *and* before your own Quit.

## Limits

- One thread: call MGF only from the thread that runs its loop.
- No drag and drop between widgets or programs, no rich text, no
  accessibility layer yet.
- A grid has at most 32 rows and columns; a line edit holds 1023 bytes.
- Lua: tree items and menu items are light userdata, good while the item
  exists.

## Files

| File | What |
|---|---|
| `src/user/lib/mgf/mgf.h` | the API, with a comment on each function |
| `src/user/lib/mgf/mgf_core.c`, `mgf_hit.c`, `mgf_focus.c` | widgets, signals, context menus, hit testing, the focus |
| `src/user/lib/mgf/mgf_window.c` | windows, input, the loop, timers, popups |
| `src/user/lib/mgf/mgf_layout.c`, `mgf_dist.c` | box, grid and form layouts |
| `src/user/lib/mgf/mgf_paint.c` | painting, clipping, the theme's parts |
| `src/user/lib/mgf/mgf_controls.c`, `mgf_input.c`, `mgf_textedit.c`, `mgf_image.c`, `mgf_stream.c` | the controls |
| `src/user/lib/mgf/mgf_list.c`, `mgf_tree.c`, `mgf_scroll.c`, `mgf_sort.c` | lists, trees, scrolling |
| `src/user/lib/mgf/mgf_menu.c`, `mgf_frame.c`, `mgf_shortcut.c`, `mgf_keys.c`, `mgf_keyname.c` | menus, tool and status bars, tabs, splitter, shortcuts, key names |
| `src/user/lib/mgf/mgf_dialog.c` | dialogs, the system's dialogs |
| `src/user/lib/mgf/mgf_ui.c`, `mgf_uiname.c` | Qt Designer forms |
| `src/user/apps/lua/luamgf.c` | the Lua binding |
| `src/user/apps/mgftest/mgftest.c`, `src/packs/tests/lua/mgfluatest.lua` | the tests |

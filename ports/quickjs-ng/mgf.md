# qjs:mgf: LeptOS's widgets in JavaScript

`qjs:mgf` is MGF, LeptOS's widget toolkit (`docs/mgf.md`), for QuickJS-ng's
`qjs`. It has the same shape as Lua's `mgf` module (`lua/lua_api.md`) in
JavaScript's ways: camelCase names, indexes from 0, `null` for none.

```js
import * as mgf from "qjs:mgf";

const win = mgf.window("Hello", 320, 160);
const col = win.vbox();
const name = col.lineedit("").setPlaceholder("Your name");
col.button("&Greet").on("clicked", () =>
    mgf.message(win, "info", "ok", "Hello, " + name.text()));
mgf.run();                      // until the last window closes, or mgf.quit
```

`examples/notes.js` is a whole notepad: a menu bar, open and save, a
question before losing work.

## Widgets are values

A widget is an object with methods (`w.text()`), and it holds fields of
yours too (`w.count = 3`). The same widget always comes back as the same
object (`w.parent()`, a handler's argument). When a widget is destroyed
(`w.destroy()`, its window's `close()` or close box), the object stays but
is dead: `w.alive()` is false and its other methods throw.

Setters return the widget, so they chain:
`col.button("OK").setAlign("end").setDefault()`.

## Making them

A window: `mgf.window(title, width, height [, "resizable" | "dialog"])`,
or `mgf.offscreen(width, height)` (never shown; for tests). Then each
widget is made by its parent's method:

| Method | |
|---|---|
| `vbox()`, `hbox()`, `grid()`, `form()`, `panel()` | layouts and a plain container |
| `groupbox(title)` | a frame with a title, its children in a column |
| `label(text)`, `button(text)`, `checkbox(text, checked)`, `radio(text)` | `&` marks the Alt letter |
| `lineedit(text)`, `textedit(text)` | a line, many lines |
| `spinbox(min, max, value)`, `slider(min, max, value [, vertical])`, `progress(max)` | numbers |
| `image(path)`, `separator()`, `spacer()` | |
| `listbox()`, `listview()`, `combobox()`, `tree()` | lists and trees |
| `tabs()`, `scrollarea()`, `splitter([vertical])` | |
| `menubar()`, `toolbar()`, `statusbar()` | a window's bars |

## Every widget

| Method | |
|---|---|
| `text()`, `setText(s)` | a label's, a button's, a field's text; a window's title |
| `name()`, `setName(s)`, `find(name)` | names (`null` for none), and finding a widget at or under this one |
| `className()` | `"button"`, `"list"` (list boxes and list views), `"combobox"`... |
| `parent()`, `window()`, `children()` | the tree |
| `enabled()`, `setEnabled([on])`, `visible()`, `setVisible([on])` | |
| `focus()`, `focused()`, `focusWidget()` | give it the keyboard; has it; which widget of its window has |
| `checked()`, `setChecked([on])` | check boxes, radio buttons |
| `value()`, `setValue(n)`, `setRange(min, max)` | a spin box's, slider's or progress bar's number; a list's, combo box's or tab's current one from 0 (`null`: none); a splitter's position |
| `geometry()`, `windowRect()`, `setGeometry(x, y, w, h)` | `{x, y, width, height}`, after `layout()` |
| `sizeHint()`, `setSizeHint(w, h)` | |
| `update()`, `layout()` | paint again; lay its window out now |
| `destroy()`, `close()` | it and its children; its window |
| `resize(w, h)` | its window |
| `widgetAt(x, y)` | the widget under a point |

**Layout.** `setStretch([n])` (1 without n), `setSpacing(px)`,
`setMargins(px)`, `setAlign("fill" | "start" | "center" | "end")`; in a
grid `child.place(row, col [, rows, cols])`, `grid.colStretch(c, n)`,
`grid.rowStretch(r, n)`; in a form `form.row("&Label", field)` (the field
made in the form; returns the label).

**Controls.** `label.setBuddy(w)`, `label.setWrap(lines)`;
`button.setDefault([on])`, `button.setCancel([on])`;
`lineedit.setPlaceholder(s)`, `setPassword([on])`, `setMax(chars)`;
`textedit.setReadonly([on])`; `slider.setColor(0xRRGGBB | null)`;
`image.setImage(path)` (throws if it cannot be read).

## Handlers

`w.on(signal, fn)` calls `fn(widget)` with `this` the widget it listens
on (for `"context"` the argument may be a child). `w.off(signal [, fn])`
removes one, or all of that signal's.

| Signal | When |
|---|---|
| `"clicked"` | a button pressed and released (or Space, Enter) |
| `"changed"` | its value changed: text, a check, a number, the current row, a page |
| `"activated"` | Enter or a double click on an item |
| `"close"` | a window's close box: `w.cancel()` keeps it open |
| `"resized"`, `"focusIn"`, `"focusOut"` | |
| `"destroyed"` | it is about to go: it is still alive in the handler |
| `"sorted"`, `"expanding"` | a list's header clicked; a tree item opening (`tree.eventItem()`) |
| `"context"` | a right click, the Menu key, Shift+F10: where, `w.contextPos()` (`{x, y}`); which row, `list.rowAt(x, y)` |

Qt's names work too (`"toggled"`, `"valueChanged"`, `"textChanged"`,
`"returnPressed"`...), and numbers from `mgf.SIGNAL_USER` (100) are yours:
`w.emit(signal)` calls the handlers and returns true if one called
`w.cancel()`. `win.shortcut("Ctrl+S", fn)` works anywhere in the window.

**Errors.** An exception in a handler (or a timer, a menu item, a
virtual list's cell function) stops the loop that runs, `mgf.run()` or a
dialog's `run()`, and comes out of it. If a call of yours set the handler
off (`w.setValue(3)`, `w.emit(...)`), it comes out of that call instead,
for you to catch.

**async.** Promise jobs run after each handler, so a handler may be an
`async` function. If its promise rejects, that is the handler's exception:
it stops the loop that runs then. `os.setTimeout` from `qjs:os` does not
run while `mgf.run()` does: use `mgf.timer`.

## Lists, combo boxes, tabs, bars

| | |
|---|---|
| `list.add(text)` | a row: its index |
| `list.addColumn(title [, width])` | a list view's column (`width` -1: what is left) |
| `list.cell(row [, col])`, `list.setCell(row, col, text)` | |
| `list.setIcon(row, rgba, width, height)` | RGBA bytes (a `Uint8Array` or `ArrayBuffer`), copied |
| `list.remove(row)`, `list.clear()`, `list.count()` | |
| `list.setMulti([on])`, `list.selected(row)`, `list.select(row [, on])` | several rows |
| `list.rowAt(x, y)` | the row at a point (`null`: none) |
| `list.sort([col, descending])`, `list.sortColumn()` | `{column, descending}` or `null` |
| `list.setVirtual(rows, (row, col) => text)` | rows of yours: only those in view are asked for |
| `combo.add(text)`, `combo.clear()`, `combo.count()`, `combo.isOpen()` | `text()` is the chosen item's |
| `tabs.add(title)` | the page: a column to fill |
| `toolbar.add(text [, rgba, width, height])`, `toolbar.addSeparator()` | a tool button (`"clicked"`) |
| `statusbar.message(text)` | |
| `area.setWidget(w)`, `area.scrollTo(x, y)`, `area.offset()` | |
| `splitter.setPos(px)`, `splitter.pos()` | `null` until laid out |

## Trees

Items are `TreeItem` objects; like widgets, the same item always comes
back as the same object, and it holds fields of yours (`item.path =
"/home"`). A removed item is dead (`item.alive()` false), and so are its
children. The tree's methods take them:

`tree.addItem(parent | null, text)` (null: at the top),
`tree.removeItem(item)`, `tree.clear()`, `tree.itemText(item)`,
`tree.setItemText(item, text)`, `tree.setItemIcon(item, rgba, w, h)`,
`tree.itemChildren(item | null)`, `tree.itemParent(item)`,
`tree.expand(item [, open])`, `tree.expanded(item)`,
`tree.setExpandable(item [, on])` (a folder not read yet: fill it on
`"expanding"`), `tree.currentItem()`, `tree.setCurrentItem(item)`,
`tree.eventItem()`, `tree.sort(item | null)`. `item.tree()` is its tree.

## Menus

```js
const file = mgf.menu();
const save = file.add("&Save", "Ctrl+S", (text, checked, item) => { ... });
view.add("&Status bar", null, (t, on) => status.setVisible(on), { checked: true });
file.addSeparator();
file.addSubmenu("&Recent", recent);
win.menubar().add("&File", file).add("&View", view);
```

`menu.add(text, shortcut | null, fn [, {checkable, checked, enabled}])`
returns the item: `item.setEnabled([on])`, `item.setChecked([on])`,
`item.setCheckable([on])`, `item.checked()`, `item.text()`. A menu goes
to one place only: one menu bar, or one submenu item. It is freed with
the window it went to (`menu.alive()` then false). A context menu is
shown with `w.popup(menu, x, y)`; it is yours, and the window keeps it
while it may be shown.

## Dialogs

```js
const d = mgf.dialog(win, "Rename", 300, 120);
const col = d.vbox();
const name = col.lineedit(old);
d.buttons(col);                 // OK and Cancel ("ok", "cancel" or "okcancel")
if (d.run())                    // 1 for OK, 0 for Cancel; d.done(result) ends it
    rename(name.text());
d.close();
```

The system's, each waiting for its answer (`null` when cancelled):
`mgf.message(win, "info" | "warning" | "error", "ok" | "okcancel" |
"yesno", text)` (true for OK/Yes), `mgf.input(win, prompt, initial)`,
`mgf.openFile(win, filter, dir)`, `mgf.saveFile(win, filter, dir)`,
`mgf.pickFolder(win, dir)`, `mgf.pickColor(win, 0xRRGGBB)`,
`mgf.pickFont(win, filter)`. `win` may be `null`.

## Qt Designer forms

```js
const ui = mgf.ui(win, "/apps/myapp/share/myapp/main.ui");   // throws if it cannot
ui.connect({
    on_save_clicked(w) { ... },             // on_<objectName>_<signal>, this === w
    on_size_valueChanged(w) { ... },
});
ui.loadValues(home + "/.config/myapp/settings");
print(ui.get("size"), ui.widget("save").text());

const [d, form] = mgf.uiDialog(win, "/apps/myapp/share/myapp/prefs.ui", { buttonsEnd: false });
if (d.run())
    form.saveValues(path);
d.close();
```

`ui.connect` returns how many handlers it connected; slots connected in
Designer's signal/slot editor find their handler by the slot's name too.
`ui.values()` is an object of every field's text, `ui.set(name, value)`,
`ui.title()`, `ui.root()`. A form dies with its widgets (`ui.alive()`).

## Loops of your own, timers, the theme

`mgf.process([ms])` handles what came in (waiting up to `ms`, 0 by
default) and returns true once it is time to stop. `mgf.timer(ms, fn
[, repeat])` calls `fn(id)` and returns the id; `mgf.timerStop(id)`.
`mgf.quit([code])` ends `mgf.run()`, which returns the code (0 when the
last window closed).

`mgf.color(name)` is a theme colour as 0xRRGGBB: `"bg"`, `"text"`,
`"dim"`, `"field"`, `"sel"`, `"onsel"`, `"ink"`, `"strip"`, `"rule"`,
`"primary"`, `"primaryText"`, `"button"`, `"buttonText"`, `"caret"`.
`mgf.textWidth(s)`, `mgf.textHeight()` measure in the user's font;
`mgf.compareNatural(a, b)` sorts as people expect ("file2" before
"file10").

## Tests

As in C: windows from `mgf.offscreen(w, h)`,
`win.feedMouse(kind, x, y, buttons, wheel)`,
`win.feedKey(scancode, extended, pressed, mods, text)`, `win.repaint()`,
`win.pixels()` (`{width, height, data}`, `data` a `Uint32Array` of
XRGB), `mgf.popupTop()`.

## Limits

- One thread, one context: `qjs:mgf` cannot be imported in a `Worker`.
- No widget classes of your own from JavaScript yet (`MgfClass`: paint
  and events).
- A list's or tree's data pointer is not offered: keep your own arrays,
  or fields on tree items.
- A form connects at most 64 handlers in one table internally; `connect`
  splits a bigger object by itself.

## How it is built and tested

`quickjs-mgf.c` is the module; `build.sh` builds it into `qjs` (CMake
option `QJS_LEPTOS_MGF`), and `qjs.c` registers it as `qjs:mgf`.
For a program of yours compiled with `qjsc`, link `quickjs-mgf.c` and
pass `-M qjs:mgf,mgf`.

`test/run_tests.sh` runs `test/mgf_test.js` on Linux against
`test/mock_mgf.c`, a stand-in for libmgf, under AddressSanitizer and
UBSan, with QuickJS's assertions on (a JS value left behind fails at
exit). The stand-in checks the binding's ownership and lifetimes, not
MGF's behaviour: on LeptOS, try `examples/notes.js`.

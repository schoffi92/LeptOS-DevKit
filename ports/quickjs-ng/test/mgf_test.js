// mgf_test.js - the qjs:mgf binding against mock_mgf.c (run_tests.sh).
import * as mgf from "qjs:mgf";
import * as std from "qjs:std";

let failed = 0, passed = 0;
function ok(cond, what) {
    if (cond) passed++;
    else { failed++; print("FAIL: " + what); }
}
function throws(fn, re, what) {
    try { fn(); } catch (e) { ok(re.test(String(e)), what + " (got " + e + ")"); return; }
    ok(false, what + " (no exception)");
}
function test(name, fn) {
    try { fn(); } catch (e) { failed++; print("FAIL: " + name + ": " + e + "\n" + e.stack); }
    std.gc();
}

test("identity and fields", () => {
    const win = mgf.window("T", 200, 100);
    const col = win.vbox();
    const b = col.button("&OK");
    b.count = 3;
    ok(b.parent() === col, "parent is the same object");
    ok(col.children()[0] === b, "children");
    ok(col.children()[0].count === 3, "fields stay");
    ok(b.window() === win, "window");
    ok(b.className() === "button", "className");
    ok(String(b) === "[object Widget]", "toStringTag");
    ok(b.setText("Go") === b && b.text() === "Go", "setText chains");
    ok(b.setName("go").name() === "go" && win.find("go") === b, "names and find");
    ok(col.label("x").name() === null, "no name: null");
    win.close();
    ok(!b.alive() && !win.alive(), "dead after close");
    throws(() => b.text(), /destroyed/, "methods of a dead widget throw");
});

test("signals, off, this and the argument", () => {
    const win = mgf.window("T", 200, 100);
    const s = win.vbox().spinbox(0, 10, 5);
    let seen = [];
    function h(w) { seen.push([this === s, w === s, w.value()]); }
    s.on("changed", h);
    s.on("valueChanged", () => seen.push("qt"));      // Qt's name
    s.setValue(7);
    ok(seen.length === 2 && seen[0][0] && seen[0][1] && seen[0][2] === 7 && seen[1] === "qt", "handlers in order");
    s.off("changed", h);
    seen = [];
    s.setValue(8);
    ok(seen.length === 1 && seen[0] === "qt", "off removes one");
    s.off("changed");
    seen = [];
    s.setValue(9);
    ok(seen.length === 0, "off without a function removes all");
    throws(() => s.on("nope", () => {}), /no such signal/, "unknown signal");
    throws(() => s.on("changed", 3), /function/, "handler must be a function");
    // a handler removing itself while it runs
    let n = 0;
    const self = () => { n++; s.off("changed", self); };
    s.on("changed", self);
    s.setValue(1); s.setValue(2);
    ok(n === 1, "a handler can remove itself");
    // user signals and cancel
    s.on(mgf.SIGNAL_USER + 1, (w) => w.cancel());
    ok(s.emit(mgf.SIGNAL_USER + 1) === true, "emit reports cancel");
    win.close();
});

test("exceptions: from emit, caught by the caller", () => {
    const win = mgf.window("T", 200, 100);
    const c = win.vbox().checkbox("x", false);
    c.on("changed", () => { throw new Error("boom"); });
    throws(() => c.setChecked(true), /boom/, "a handler's exception comes out of setChecked");
    c.off("changed");
    c.setChecked(false);
    ok(!c.checked(), "and things go on after it");
    win.close();
});

test("exceptions: from a timer, out of run()", () => {
    const win = mgf.window("T", 200, 100);
    let after = 0;
    mgf.timer(10, () => { throw new TypeError("in timer"); });
    mgf.timer(20, () => { after++; win.close(); });
    throws(() => mgf.run(), /in timer/, "run throws the handler's exception");
    ok(after === 0, "run stopped at once");
    ok(win.alive(), "the window is still there");
    ok(mgf.run() === 0 && after === 1, "run again: the other timer, then the window closes");
});

test("async handlers: promise jobs run", () => {
    const win = mgf.window("T", 200, 100);
    let order = [];
    mgf.timer(5, async () => {
        order.push("a");
        await null;
        order.push("b");
        win.close();
    });
    mgf.run();
    ok(order.join() === "a,b", "await inside a handler");
    const w2 = mgf.window("T", 1, 1);
    mgf.timer(5, async () => { await null; throw new Error("late"); });
    const t = mgf.timer(50, () => w2.close());
    throws(() => mgf.run(), /late/, "a rejected async handler stops run");
    ok(w2.alive(), "before the window's timer");
    mgf.timerStop(t);
    w2.close();
});

test("timers: repeat, stop, stop from inside", () => {
    const win = mgf.window("T", 1, 1);
    let n = 0;
    const id = mgf.timer(10, (tid) => {
        ok(tid === id, "the id comes as the argument");
        if (++n === 3) { mgf.timerStop(tid); win.close(); }
    }, true);
    mgf.run();
    ok(n === 3, "repeating timer stopped from inside");
    const w2 = mgf.window("T", 1, 1);
    const t = mgf.timer(10, () => ok(false, "a stopped timer fires"));
    mgf.timerStop(t);
    mgf.timer(20, () => w2.close());
    mgf.run();
});

test("destroyed handlers run, and can use the widget", () => {
    const win = mgf.window("T", 1, 1);
    const l = win.vbox().label("bye");
    let text = null;
    l.on("destroyed", (w) => { text = w.text(); w.extra = 1; });
    win.close();
    ok(text === "bye", "destroyed handler saw the widget alive");
    ok(!l.alive(), "then it is dead");
});

test("lists, combo boxes, tabs: value() from 0, null for none", () => {
    const win = mgf.window("T", 1, 1);
    const col = win.vbox();
    const list = col.listview();
    list.addColumn("Name", 100);
    ok(list.add("a") === 0 && list.add("b") === 1, "add returns the row");
    list.setCell(1, 1, "b1");
    ok(list.cell(1, 1) === "b1" && list.cell(0) === "a", "cells");
    ok(list.value() === null, "no current row: null");
    list.setValue(1);
    ok(list.value() === 1 && list.count() === 2, "current row");
    list.setValue(null);
    ok(list.value() === null, "setValue(null): none");
    ok(list.rowAt(0, 25) === 1 && list.rowAt(0, 999) === null, "rowAt");
    list.setIcon(0, new Uint8Array(16 * 16 * 4), 16, 16);
    throws(() => list.setIcon(0, new Uint8Array(10), 16, 16), /bytes/, "an icon too small");
    list.remove(0);
    ok(list.count() === 1, "remove");
    list.clear();
    ok(list.count() === 0, "clear");
    const combo = col.combobox();
    combo.add("x"); combo.add("y");
    combo.setValue(1);
    ok(combo.value() === 1 && combo.text() === "y" && combo.count() === 2, "combo");
    const tabs = col.tabs();
    const page = tabs.add("&One");
    ok(page.parent() === tabs && tabs.value() === 0, "tabs: a page, current 0");
    throws(() => col.add("x"), /not for a vbox/, "add on a box");
    const v = col.listbox();
    v.setVirtual(1000, (row, col) => "r" + row + "c" + col);
    ok(v.cell(42, 1) === "r42c1" && v.count() === 1000, "virtual list");
    v.setVirtual(10, () => { throw new Error("cellfail"); });
    throws(() => v.cell(1, 0), /cellfail/, "a cell function's exception");
    win.close();
});

test("trees: items keep their identity, die with removal", () => {
    const win = mgf.window("T", 1, 1);
    const tree = win.vbox().tree();
    const a = tree.addItem(null, "a");
    const a1 = tree.addItem(a, "a1");
    const a2 = tree.addItem(a, "a2");
    a1.path = "/a/a1";
    ok(tree.itemChildren(a)[0] === a1 && tree.itemChildren(a)[0].path === "/a/a1", "same item object");
    ok(tree.itemParent(a1) === a && tree.itemParent(a) === null, "parents");
    ok(tree.itemChildren(null)[0] === a && a1.tree() === tree, "top items, tree()");
    let opened = null;
    tree.on("expanding", (t) => { opened = t.eventItem(); });
    tree.expand(a);
    ok(opened === a && tree.expanded(a), "expanding gives the item");
    tree.setItemText(a2, "two");
    ok(tree.itemText(a2) === "two", "item text");
    tree.removeItem(a);
    ok(!a.alive() && !a1.alive() && !a2.alive(), "removing an item kills it and its children");
    throws(() => tree.itemText(a1), /removed/, "a removed item throws");
    const b = tree.addItem(null, "b");
    const other = win.vbox().tree();
    throws(() => other.itemText(b), /another tree/, "an item of another tree");
    tree.clear();
    ok(!b.alive(), "clear kills items");
    const c = tree.addItem(null, "c");
    win.close();
    ok(!c.alive() && c.tree() === null, "the tree's destruction kills items");
});

test("menus: callbacks, ownership, death with the window", () => {
    const win = mgf.window("T", 1, 1);
    const file = mgf.menu();
    let got = [];
    const it = file.add("&Save", "Ctrl+S", (text, checked, item) => got.push(text, checked, item === it));
    file.add("&Wrap", null, (t, checked) => got.push(checked), { checked: false });
    const sub = mgf.menu();
    sub.add("Deep", null, () => got.push("deep"));
    file.addSubmenu("&More", sub);
    win.menubar().add("&File", file);
    throws(() => win.menubar().add("&Again", file), /already given/, "a menu goes to one place");
    throws(() => mgf.menu().addSubmenu("x", sub), /already given/, "a submenu too");
    win.feedKey(0, 0, 1, 0, "choose:0");
    ok(got[0] === "&Save" && got[1] === false && got[2] === true, "menu callback args");
    got = [];
    win.feedKey(0, 0, 1, 0, "choose:1");
    ok(got[0] === true, "checkable item flips");
    it.setEnabled(false).setChecked(true);
    ok(it.checked() && it.text() === "&Save", "item methods");
    win.close();
    ok(!file.alive() && !sub.alive(), "menus die with their window");
    throws(() => file.add("x", null, () => {}), /freed/, "a dead menu throws");
    throws(() => it.text(), /freed/, "a dead menu's item throws");
    // a context menu: ours to keep; popped up then dropped
    const w2 = mgf.window("T", 1, 1);
    let ctx = mgf.menu();
    let chosen = 0;
    ctx.add("Open", null, () => chosen++);
    w2.popup(ctx, 1, 2);
    ctx = null;
    std.gc();
    w2.feedKey(0, 0, 1, 0, "choose:0");
    ok(chosen === 1, "a popped-up menu outlives its last reference");
    w2.close();
});

test("shortcuts", () => {
    const win = mgf.window("T", 1, 1);
    let n = 0;
    win.shortcut("Ctrl+S", (w) => { n++; ok(w === win, "shortcut gets the window"); });
    throws(() => win.vbox().shortcut("Ctrl+S", () => {}), /window/, "only on a window");
    throws(() => win.shortcut("not a shortcut at all", () => {}), /not a shortcut/, "bad keys");
    win.feedKey(0, 0, 1, 0, "shortcut");
    ok(n === 1, "shortcut called");
    win.close();
});

test("dialogs: run, done, exceptions end them", () => {
    const win = mgf.window("T", 1, 1);
    const d = mgf.dialog(win, "Ask", 200, 100);
    const col = d.vbox();
    col.lineedit("x");
    d.buttons(col);
    mgf.timer(5, () => d.done(1));
    ok(d.run() === 1, "dialog result");
    d.close();
    const d2 = mgf.dialog(win, "Ask", 200, 100);
    mgf.timer(5, () => { throw new Error("in dialog"); });
    throws(() => d2.run(), /in dialog/, "an exception ends the dialog and comes out of run");
    d2.close();
    ok(mgf.message(win, "info", "ok", "hi") === true && mgf.message(null, "info", "yesno", "?") === false, "message");
    ok(mgf.input(win, "Name?", "jack") === "jack" && mgf.saveFile(win) === null, "input, saveFile");
    ok(mgf.openFile(win, ".txt", null) === "/home/jack/a.txt", "openFile");
    ok(mgf.pickColor(win, 0x00FF00) === 0xFF00FF && mgf.pickFont(win) === null, "pickColor, pickFont");
    win.close();
});

test("forms: connect in chunks of 64, values, death", () => {
    const win = mgf.window("T", 1, 1);
    const ui = mgf.ui(win, "<mock n=70>");
    const hits = [];
    const handlers = {};
    for (let i = 0; i < 70; i++)
        handlers["on_b" + i + "_clicked"] = function (w) { hits.push(i, this === w); };
    handlers.notAFunction = 3;
    ok(ui.connect(handlers) === 70, "70 handlers connected");
    ui.widget("b0").emit("clicked");
    ui.widget("b65").emit("clicked");
    ui.widget("b69").emit("clicked");
    ok(hits.join() === "0,true,65,true,69,true", "each handler is its own");
    ok(ui.set("b1", "hello") && ui.get("b1") === "hello" && ui.get("nope") === null, "get, set");
    ok(ui.values().b1 === "hello", "values");
    ok(ui.title() === "Mock form" && ui.root().parent() === win, "title, root");
    throws(() => mgf.ui(win, "garbage"), /not a form \(line 3\)/, "a bad form");
    const [d, form] = mgf.uiDialog(win, "<mock n=2>");
    ok(form.widget("b1").window() === d, "uiDialog");
    d.close();
    ok(!form.alive(), "the form dies with its dialog");
    throws(() => form.widget("b1"), /destroyed/, "a dead form throws");
    win.close();
    ok(!ui.alive(), "dead");
});

test("odds and ends", () => {
    const win = mgf.window("T", 300, 200, "resizable");
    const col = win.vbox();
    ok(col.setStretch(1).setAlign("center") === col, "layout setters chain");
    throws(() => col.setAlign("middle"), /fill, start/, "bad align");
    const g = col.grid();
    g.label("x").place(0, 1);
    g.colStretch(1, 1);
    throws(() => col.colStretch(1, 1), /not for a vbox/, "colStretch on a box");
    const form = col.form();
    const name = form.lineedit("");
    ok(form.row("&Name:", name).className() === "label", "form row");
    throws(() => form.row("x", col.lineedit("")), /made in the form/, "a field from elsewhere");
    ok(win.geometry().width === 300 && win.resize(400, 300) && win.geometry().width === 400, "geometry, resize");
    ok(mgf.color("text") === 0x101010 && mgf.textWidth("abc") === 21 && mgf.textHeight() === 16, "theme");
    throws(() => mgf.color("pink"), /colour/, "bad colour");
    const px = win.pixels();
    ok(px.width === 2 && px.data[0] === 0x112233, "pixels");
    const tb = win.toolbar();
    ok(tb.add("Open", new Uint8Array(8 * 8 * 4), 8, 8).className() === "toolbutton", "toolbar icon");
    ok(win.statusbar().message("ready").text() === "ready", "statusbar");
    const sp = col.splitter(true);
    ok(sp.pos() === null && sp.setPos(50).pos() === 50, "splitter");
    ok(col.image("x.png").setImage("y.png").alive(), "image");
    throws(() => col.image(null).setImage("missing.png"), /error 2/, "image error");
    ok(mgf.process(0) === false, "process");
    win.close();
    ok(mgf.process(0) === true, "process: no windows left");
});

print(`${passed} passed, ${failed} failed`);
if (failed)
    throw new Error(failed + " failed");    // not std.exit: the runtime is freed, leaks show

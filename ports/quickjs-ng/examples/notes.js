// notes.js - a small notepad on qjs:mgf: a menu, a text, a status line,
// open and save with the system's dialogs, a question before losing work.
//
//   qjs notes.js [file]
import * as mgf from "qjs:mgf";
import * as std from "qjs:std";

const win = mgf.window("Notes", 560, 400, "resizable");
const text = win.vbox().textedit("").setStretch(1);
const status = win.statusbar();
let path = scriptArgs[1] || null;
let dirty = false;

function show() {
    win.setText((dirty ? "*" : "") + (path ? path.split("/").pop() : "Untitled") + " - Notes");
    status.message(path || "Not saved yet");
}

function load(p) {
    const s = std.loadFile(p);
    if (s === null) {
        mgf.message(win, "error", "ok", "Could not read " + p);
        return;
    }
    text.setText(s);
    path = p;
    dirty = false;
    show();
}

function save(as) {
    const p = as || !path ? mgf.saveFile(win, ".txt", null) : path;
    if (!p)
        return false;
    const f = std.open(p, "w");
    if (!f) {
        mgf.message(win, "error", "ok", "Could not write " + p);
        return false;
    }
    f.puts(text.text());
    f.close();
    path = p;
    dirty = false;
    show();
    return true;
}

// true if it is all right to throw the text away
function mayLose() {
    if (!dirty)
        return true;
    return mgf.message(win, "warning", "yesno", "Save your changes first?") ? save() : true;
}

const file = mgf.menu();
file.add("&Open...", "Ctrl+O", () => {
    if (!mayLose())
        return;
    const p = mgf.openFile(win, ".txt", null);
    if (p)
        load(p);
});
file.add("&Save", "Ctrl+S", () => save());
file.add("Save &as...", null, () => save(true));
file.addSeparator();
file.add("&Quit", "Ctrl+Q", () => { if (mayLose()) win.close(); });

const view = mgf.menu();
view.add("&Status bar", null, (t, on) => status.setVisible(on), { checked: true });

win.menubar().add("&File", file).add("&View", view);

text.on("changed", () => { if (!dirty) { dirty = true; show(); } });
win.on("close", (w) => { if (!mayLose()) w.cancel(); });

if (path)
    load(path);
show();
text.focus();
mgf.run();

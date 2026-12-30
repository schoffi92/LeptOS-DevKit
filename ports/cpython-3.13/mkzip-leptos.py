"""mkzip-leptos.py LIB SYSCONFIGDATA OUT.zip - the standard library in one zip,
for build-leptos.sh: what build.sh puts there from "make libinstall", compiled
(.pyc, no sources), without what cannot run on LeptOS or is only for CPython's
own tests and tools."""
import importlib._bootstrap_external as external
import os, sys, zipfile

LEFT_OUT = {"test", "tests", "idlelib", "tkinter", "turtledemo", "turtle.py", "ensurepip", "__phello__",
            "__pycache__", "site-packages", "_pyrepl/windows_console.py", "venv/scripts/nt"}
WHERE = "/apps/python/lib/python313.zip/"        # what tracebacks say

lib, sysconfigdata, out = sys.argv[1:]
files = {"_sysconfigdata__linux_.py": sysconfigdata, "LICENSE.txt": os.path.join(lib, "..", "LICENSE")}
for folder, folders, names in os.walk(lib):
    inside = os.path.relpath(folder, lib).replace(os.sep, "/")
    inside = "" if inside == "." else inside + "/"
    folders[:] = [f for f in folders if f not in LEFT_OUT and inside + f not in LEFT_OUT]
    for name in names:
        if name not in LEFT_OUT and inside + name not in LEFT_OUT:
            files[inside + name] = os.path.join(folder, name)

data = {}
for name, path in files.items():
    with open(path, "rb") as f:
        text = f.read()
    if name.endswith(".py"):
        code = compile(text, WHERE + name, "exec", dont_inherit=True)
        data[name + "c"] = external._code_to_hash_pyc(code, external._imp.source_hash(external._RAW_MAGIC_NUMBER, text), False)
    else:
        data[name] = text

# The same zip for the same files: sorted, and every date the same.
with zipfile.ZipFile(out, "w") as z:
    for name in sorted(data):
        info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = 0o644 << 16
        z.writestr(info, data[name], compresslevel=9)
print(out, len(data), "files")

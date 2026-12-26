"""micro_pty.py MICRO WORKDIR - micro in a pseudo-terminal of 80x25, drawn on
ports/nano/test/leptos_term.Screen (what LeptOS's Terminal does, no more),
with TERM=ansi and LANG=C as LeptOS starts programs. Each check prints PASS
or FAIL; the exit status is the number of failures.

Environment: MICRO_ENV, extra NAME=VALUE words for micro's environment
(LD_LIBRARY_PATH for the host build).
"""

import fcntl
import os
import pty
import re
import select
import shutil
import signal
import struct
import sys
import termios
import time

sys.dont_write_bytecode = True   # no __pycache__ in the port's folder
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "nano", "test"))
from leptos_term import Screen  # noqa: E402

MICRO, WORK = sys.argv[1:3]
ROWS, COLS = 25, 80
fails = 0

ESC = b"\x1b"
CTRL = {c: bytes([ord(c) - 96]) for c in "abcdefghijklmnopqrstuvwxyz"}
DOWN, END, DELETE, PGDN = ESC + b"[B", ESC + b"[F", ESC + b"[3~", ESC + b"[6~"
SHIFT_RIGHT = ESC + b"[1;2C"


def check(name, ok, detail=""):
    global fails
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else ": " + detail))
    if not ok:
        fails += 1


class Micro:
    def __init__(self, args, rows=ROWS, cols=COLS):
        self.screen = Screen(rows, cols)
        self.out = b""
        pid, fd = pty.fork()
        if pid == 0:
            os.chdir(WORK)
            env = {"TERM": "ansi", "HOME": WORK, "LANG": "C", "PATH": "/bin:/usr/bin",
                   "SHELL": "/bin/sh"}
            for kv in os.environ.get("MICRO_ENV", "").split():
                k, v = kv.split("=", 1)
                env[k] = v
            os.execve(MICRO, [MICRO] + args, env)
        self.pid, self.fd = pid, fd
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
        self.settle()

    def settle(self, quiet=0.5, limit=10.0):
        end = time.time() + limit
        while time.time() < end:
            r, _, _ = select.select([self.fd], [], [], quiet)
            if not r:
                return
            try:
                data = os.read(self.fd, 65536)
            except OSError:
                return
            if not data:
                return
            self.out += data
            self.screen.feed(data)

    def keys(self, *chunks):
        for chunk in chunks:
            os.write(self.fd, chunk)
            self.settle(0.3)
        self.settle()

    def command(self, text):
        self.keys(CTRL["e"], text.encode() + b"\r")

    def resize(self, rows, cols):
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
        os.kill(self.pid, signal.SIGWINCH)
        self.settle()

    def wait(self):
        end = time.time() + 10
        while time.time() < end:
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                return os.WEXITSTATUS(status) if os.WIFEXITED(status) else -os.WTERMSIG(status)
            self.settle(0.1, 0.5)
        os.kill(self.pid, 9)
        return None

    def kill(self):
        try:
            os.kill(self.pid, 9)
            os.waitpid(self.pid, 0)
        except OSError:
            pass

    def rows_with(self, text):
        return [i for i in range(self.screen.rows) if text in self.screen.text(i)]

    def unsupported(self):
        return sorted(set(self.screen.unsupported))


def fresh():
    shutil.rmtree(WORK, ignore_errors=True)
    os.makedirs(WORK)
    with open(os.path.join(WORK, "a.txt"), "w") as f:
        f.write("hello world\nline two\n")
    with open(os.path.join(WORK, "main.go"), "w") as f:
        f.write('package main\n\nimport "fmt"\n\nfunc main() {\n\t// a comment\n\tfmt.Println("hi")\n}\n')


# 1. Start, draw, edit, save, quit.
fresh()
m = Micro(["a.txt"])
check("draws the file", m.screen.text(0).endswith("hello world") and m.screen.text(1).endswith("line two"),
      m.screen.dump())
check("status line", bool(m.rows_with("a.txt (1,1)")), m.screen.dump())
m.keys(b"XY", DELETE, DOWN, END, b"!", CTRL["s"])
m.keys(CTRL["q"])
code = m.wait()
check("quits with status 0", code == 0, str(code))
with open(os.path.join(WORK, "a.txt")) as f:
    text = f.read()
check("edits saved (type, Delete, Down, End)", text == "XYello world\nline two!\n", repr(text))
attrs = termios.tcgetattr(m.fd) if code is not None else None
check("terminal restored (ICANON and ECHO back)",
      attrs is not None and attrs[3] & termios.ICANON and attrs[3] & termios.ECHO, str(attrs))
check("only what the Terminal does", not m.unsupported(), str(m.unsupported()))
os.close(m.fd)

# 2. Help, splits, syntax colours, copy and paste, resize.
fresh()
m = Micro(["main.go"])
check("knows the file type (ft:go)", bool(m.rows_with("ft:go")), m.screen.dump())
fg = set(re.findall(rb"\x1b\[((?:3|9)[0-7])m", m.out))
check("syntax colours (3 or more colours)", len(fg) >= 3, repr(sorted(fg)))
m.keys(CTRL["g"])
check("help (Ctrl-G)", bool(m.rows_with("Micro help text")), m.screen.dump())
m.keys(CTRL["q"])
m.command("vsplit a.txt")
div = [r for r in range(ROWS - 2) if "|" in m.screen.text(r)]
check("vsplit draws an ASCII divider", len(div) > 10 and m.rows_with("hello world"), m.screen.dump())
m.keys(CTRL["q"])
m.keys(SHIFT_RIGHT * 7, CTRL["c"], END, CTRL["v"])
check("Shift+Right selects, Ctrl-C copies, Ctrl-V pastes", bool(m.rows_with("package mainpackage")), m.screen.dump())
m.resize(20, 70)
check("resize (SIGWINCH) moves the status line", bool([r for r in m.rows_with("main.go") if r == 18]),
      m.screen.dump())
check("only what the Terminal does", not m.unsupported(), str(m.unsupported()))
m.kill()
os.close(m.fd)

# 3. The terminal pane: a command in a pseudo-terminal of micro's own.
fresh()
m = Micro(["a.txt"])
m.command("term sh -c 'echo marker-$((6*7)); stty size'")
m.settle(1.0)
check("term runs a command in a pty", bool(m.rows_with("marker-42")), m.screen.dump())
sz = [m.screen.text(r) for r in range(ROWS) if m.screen.text(r).strip().replace(" ", "").isdigit()]
check("the pty has the pane's size", bool(sz) and sz[0].split()[0] in ("23", "24"), m.screen.dump())
m.keys(b"\r")
check("back to the buffer", bool(m.rows_with("hello world")), m.screen.dump())
check("only what the Terminal does", not m.unsupported(), str(m.unsupported()))
m.kill()

print("%d failed" % fails)
sys.exit(fails)

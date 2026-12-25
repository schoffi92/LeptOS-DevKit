"""nano_pty.py NANO SYNTAXDIR WORKDIR - nano in a pseudo-terminal of 80x25,
drawn on leptos_term.Screen (what LeptOS's Terminal does, no more), with
TERM=ansi as the Terminal sets it. Each check prints PASS or FAIL; the exit
status is the number of failures.
"""

import fcntl
import os
import pty
import select
import struct
import sys
import termios
import time

sys.dont_write_bytecode = True   # no __pycache__ in the port's folder
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from leptos_term import Screen  # noqa: E402

NANO, SYNTAX, WORK = sys.argv[1:4]
ROWS, COLS = 25, 80
fails = 0


def check(name, ok, detail=""):
    global fails
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else ": " + detail))
    if not ok:
        fails += 1


class Nano:
    def __init__(self, args, term="ansi"):
        self.screen = Screen(ROWS, COLS)
        self.out = b""
        pid, fd = pty.fork()
        if pid == 0:
            os.chdir(WORK)
            env = {"TERM": term, "HOME": WORK, "LANG": "C.UTF-8", "PATH": "/bin:/usr/bin"}
            os.execve(NANO, [NANO] + args, env)
        self.pid, self.fd = pid, fd
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLS, 0, 0))
        self.settle()

    def settle(self, quiet=0.4, limit=10.0):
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

    def keys(self, data, each=None):
        for chunk in (data if isinstance(data, list) else [data]):
            os.write(self.fd, chunk)
            if each:
                time.sleep(each)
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

    def rows_with(self, text):
        return [i for i in range(ROWS) if text in self.screen.text(i)]


rc_file = os.path.join(WORK, "nanorc")
with open(rc_file, "w") as f:
    f.write('include "%s/*.nanorc"\n' % SYNTAX)

# ---- 1. a new file: typed, saved, left -------------------------------------
n = Nano(["--rcfile=" + rc_file, "new.txt"])
check("title bar", n.rows_with("GNU nano") == [0], n.screen.dump())
check("help lines", any("Exit" in n.screen.text(i) for i in (ROWS - 2, ROWS - 1)), n.screen.dump())
n.keys(b"hello world\rsecond line\r")
check("typed text on screen",
      n.screen.text(1) == "hello world" and n.screen.text(2) == "second line"
      or n.screen.text(2) == "hello world" and n.screen.text(3) == "second line", n.screen.dump())
n.keys(b"\x1b[A\x1b[A\x1b[F!")                 # Up, Up, End (as the Terminal sends them), "!"
n.keys(b"\x1b[H>>")                            # Home, ">>"
n.keys(b"\x7f")                                 # Backspace (DEL, as the Terminal sends it)
n.keys(b"\x0f")                                 # ^O
check("write prompt", bool(n.rows_with("Write to File")), n.screen.dump())
n.keys(b"\r")
n.keys(b"\x18")                                 # ^X
code = n.wait()
check("exits 0", code == 0, str(code))
with open(os.path.join(WORK, "new.txt")) as f:
    got = f.read()
check("file written", got == ">hello world!\nsecond line\n\n", repr(got))
check("only what the Terminal does (1)", not n.screen.unsupported, " ".join(sorted(set(n.screen.unsupported))))
check("keypad mode asked (smkx: \\E[?2027h)", b"\x1b[?2027h" in n.out, "")

# ---- 2. scrolling: no scroll region, so nano must redraw -------------------
with open(os.path.join(WORK, "long.txt"), "w") as f:
    f.write("".join("line %03d\n" % i for i in range(1, 201)))
n = Nano(["--rcfile=" + rc_file, "long.txt"])
n.keys([b"\x1b[B"] * 40, each=0.01)            # Down x40
n.keys(b"\x1b[6~")                             # PgDn
n.keys([b"\x1b[A"] * 5, each=0.01)             # Up x5


def body_lines(screen):
    nums = []
    for i in range(ROWS):
        t = screen.text(i)
        if t.startswith("line "):
            nums.append(int(t[5:8]))
    return nums


nums = body_lines(n.screen)
check("scrolled screen is consistent", len(nums) > 15 and nums == list(range(nums[0], nums[0] + len(nums))),
      n.screen.dump())
check("scrolled past line 40", nums and nums[-1] > 40, str(nums))
n.keys(b"\x1b[5~\x1b[5~\x1b[5~\x1b[5~\x1b[5~")  # PgUp to the top
nums = body_lines(n.screen)
check("back at the top", nums[:1] == [1], n.screen.dump())
n.keys(b"\x18")
n.wait()
check("only what the Terminal does (2)", not n.screen.unsupported, " ".join(sorted(set(n.screen.unsupported))))

# ---- 3. syntax colouring, search, a long line ------------------------------
with open(os.path.join(WORK, "prog.c"), "w") as f:
    f.write('#include <stdio.h>\n/* a comment */\nint main(void) { printf("%s\\n", "x"); return 0; }\n'
            + "int very_long = 1;" * 8 + "\n")
n = Nano(["--rcfile=" + rc_file, "prog.c"])
check("colours used (setaf)", any(b"\x1b[3%dm" % d in n.out for d in range(8)) or b"\x1b[9" in n.out, "")
n.keys(b"\x17return\r")                         # ^W search
check("search found", bool(n.rows_with("return 0")), n.screen.dump())
n.keys(b"\x1b[B\x1b[F")                         # to the long line, End: nano scrolls it sideways
check("long line scrolled sideways", any("very_long = 1;" in n.screen.text(i) for i in range(ROWS)),
      n.screen.dump())
n.keys(b"\x18")
n.wait()
check("only what the Terminal does (3)", not n.screen.unsupported, " ".join(sorted(set(n.screen.unsupported))))

# ---- 4. TERM=leptos is the same entry ---------------------------------------
n = Nano(["--rcfile=" + rc_file, "new.txt"], term="leptos")
check("TERM=leptos", n.rows_with("GNU nano") == [0] and bool(n.rows_with(">hello world!")), n.screen.dump())
n.keys(b"\x18")
n.wait()
check("only what the Terminal does (4)", not n.screen.unsupported, " ".join(sorted(set(n.screen.unsupported))))

# ---- 5. an unknown TERM: a message, not a mess -------------------------------
n = Nano(["new.txt"], term="no-such-terminal")
code = n.wait()
check("unknown TERM refused", code != 0 and b"no-such-terminal" in n.out, repr(n.out[-200:]))

print("%d failed" % fails)
sys.exit(fails)

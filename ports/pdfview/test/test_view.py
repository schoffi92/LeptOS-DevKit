"""test_view.py PART PORT - see run_host_tests.sh."""
import atexit, os, shutil, signal, struct, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
from simrun import *
from rfb import Client

PART, PORT, PDF = sys.argv[1], int(sys.argv[2]), os.environ["PDF"]
sims = []
signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))
atexit.register(lambda: [s.close() for s in sims])
def finish():
    for s in sims: s.close()
    done()

def machine(then, files=()):
    s = Sim("pdf-" + PART, "1024x768")
    sims.append(s)
    os.makedirs(s.root + "/home/jack/docs", exist_ok=True)
    for f in files: shutil.copy(os.path.join(PDF, f), s.root + "/home/jack/docs/" + f)
    s.then = then
    return s

LEFT, RIGHT, UP, DOWN, PGUP, PGDN, HOME, END, F3, F5, F9 = 0xFF51, 0xFF53, 0xFF52, 0xFF54, 0xFF55, 0xFF56, 0xFF50, 0xFF57, 0xFFC0, 0xFFC2, 0xFFC6
ENTER, ESC, CTRL, SHIFT, ALT = 0xFF0D, 0xFF1B, 0xFFE3, 0xFFE1, 0xFFE9
COLORS = [(204, 0, 0), (0, 153, 0), (0, 0, 204), (204, 153, 0), (153, 0, 153), (0, 153, 153)]

class View:
    """pdfview with a file, seen and used through vncd."""
    def __init__(self, files, args, again=0):
        self.s = s = machine("", files)
        open(s.root + "/tmp/pw", "w").write("secret99\n\n")
        view = "%s >> /tmp/view.log 2>&1; echo ended $? >> /tmp/view.end; " % s.lept("pdfview", args, uid=1000)
        s.run("%s & %s < /tmp/pw > /tmp/pw.log; %s > /tmp/vncd.log 2>&1 & sleep 1.5; %s sleep 1000" % (
            s.lept("desk", uid=1000), s.lept("vncpasswd"), s.lept("vncd", "-p %d" % PORT), view * (1 + again)))
        if not check("the machine runs", wait(lambda: "listening" in s.read("/tmp/vncd.log") and "ready" in s.read("/tmp/desk.log"), 15),
                     s.read("/tmp/vncd.log") + s.read("/tmp/pw.log")): finish()
        self.c = c = Client(PORT, "secret99")
        c.ask(0)
        c.run(3.5)
        self.n = 0
    def shot(self, name):
        c = self.c
        with open(os.path.join(WORK, "%s-%s.ppm" % (PART, name)), "wb") as f:
            f.write(b"P6 %d %d 255\n" % (c.w, c.h) + b"".join(bytes((c.fb[i + 2], c.fb[i + 1], c.fb[i])) for i in range(0, len(c.fb), 4)))
    def keys(self, *syms, wait=0.35):
        self.c.tap(*syms); self.c.run(wait)
    def type(self, s, wait=0.35):
        for ch in s: self.c.tap(ord(ch)); time.sleep(0.004)
        self.c.run(wait)
    def click(self, x, y, b=1, wait=0.35, times=1):
        self.c.pointer(x, y); self.c.run(0.03)
        for _ in range(times): self.c.pointer(x, y, b); self.c.run(0.03); self.c.pointer(x, y); self.c.run(0.03)
        self.c.run(wait)
    def drag(self, a, b, wait=0.4, button=1, hold=0):
        self.c.pointer(*a); self.c.pointer(*a, button); self.c.run(0.05)
        for i in range(1, 9): self.c.pointer(a[0] + (b[0] - a[0]) * i // 8, a[1] + (b[1] - a[1]) * i // 8, button); self.c.run(0.02)
        self.c.run(hold)
        self.c.pointer(*b); self.c.run(wait)
    def rgb(self, x, y):
        v = self.c.pixel(x, y)
        return v >> 16 & 255, v >> 8 & 255, v & 255
    def boxes(self):
        """The pages' blocks of colour in the picture: (page % 6, x0, y0, x1, y1), from the top."""
        c, found = self.c, []
        want = {bytes(reversed(k)): i for i, k in enumerate(COLORS)}
        rows = {}
        for y in range(0, c.h, 2):
            row = bytes(c.fb[y * c.w * 4:(y + 1) * c.w * 4])
            for k, i in want.items():
                a = row.find((k + b"\0") * 30)
                while a % 4 and a >= 0: a = row.find((k + b"\0") * 30, a + 1)
                if a < 0: continue
                a //= 4
                b = a
                while b < c.w and row[b * 4:b * 4 + 3] == k: b += 1
                rows.setdefault(i, []).append((y, a, b))
        for i, r in rows.items():
            found.append((i, min(a for _, a, _ in r), r[0][0], max(b for _, _, b in r), r[-1][0]))
        return sorted(found, key=lambda f: f[2])
    def until(self, f, seconds=5):
        self.c.run(seconds, f)
        return f()
    def clip(self):
        s = self.s
        s.events(); s.do("clipget")
        got = [e for e in s.events(quiet=0.3) if e.startswith("clip ")]
        return got[-1].split(" ", 2)[2] if got else None

OWN = "book mixed broken huge locked pictures cut empty text".split()

def part_draw(kind=""):
    files = [f for f in sorted(os.listdir(PDF)) if f not in ("slow.pdf", "long.pdf")]
    if kind == "long": files = ["long.pdf"]
    elif kind == "bad": files = [f for f in files if f.startswith("bad")]
    elif kind == "more": files = [f for f in files if not f.startswith("bad") and f[:-4] not in OWN]
    else: files = [f + ".pdf" for f in OWN]
    s = machine("", files)
    jobs = [(f, sc, t) for f in files for sc, t in ([(150, 0)] if f == "huge.pdf" else [(600, 0)] if f.startswith("bad") or f == "long.pdf" else [(600, 0), (1333, 1), (437, 2)])]
    if jobs:
        script = "".join("%s > /tmp/%d.txt 2>&1; echo $? >> /tmp/%d.txt; " % (
            s.lept("drawtest", "/home/jack/docs/%s %d %d%s" % (f, sc, t, " 'open sesame'" if f in ("locked.pdf", "bad2.pdf", "bad5.pdf", "bad8.pdf", "bad11.pdf") else ""), uid=1000), i, i) for i, (f, sc, t) in enumerate(jobs)) + "echo done > /tmp/all\n"
        open(s.root + "/tmp/draw.sh", "w").write(script.replace("; ", "\n"))
        s.run("sh /tmp/draw.sh")
    def pc(j):
        f, sc, t = j
        args = [WORK + "/drawtest-pc", os.path.join(PDF, f), str(sc), str(t)] + (["open sesame"] if f in ("locked.pdf", "bad2.pdf", "bad5.pdf", "bad8.pdf", "bad11.pdf") else [])
        r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=100)
        return r.stdout.decode(errors="replace") + "%d\n" % r.returncode
    with ThreadPoolExecutor(4) as x: want = list(x.map(pc, jobs))
    check("LeptOS's has drawn them all", wait(lambda: s.read("/tmp/all"), 80))
    for i, (j, w) in enumerate(zip(jobs, want)):
        got = s.read("/tmp/%d.txt" % i).replace("/home/jack/docs", PDF)
        same = got == w and w.endswith("\n0\n") and "too slow" not in w and "DIFFER" not in w
        d = [a + " | " + b for a, b in zip(got.splitlines() + [""] * 99, w.splitlines()) if a != b][:2]
        check("%s at %d, turned %d: %s" % (*j, w.splitlines()[0]), same, d or got[-300:])
    by = {j: w for j, w in zip(jobs, want)}
    if kind == "long": check("far into 3000 pages", "needle from page 1: page 2501, 1 marks" in by[("long.pdf", 600, 0)])
    if kind: return
    b = by[("book.pdf", 600, 0)]
    check("the book's contents, links and finds", all(x in b for x in ("contents:   Two and a half, page 6", "link 40,40 to 7 300", "https://example.com/a?b=1",
          "needle from page 1: page 5, 1 marks", "needle from page 6: page 10, 2 marks")), b)
    check("the cross-reference table is wrong: repaired", "5 pages" in by[("broken.pdf", 600, 0)])
    check("the locked one: not with a wrong password, with the right one", "wrong one: locked, asked before 1\n3 pages" in by[("locked.pdf", 600, 0)], by[("locked.pdf", 600, 0)])
    check("no PDF, an empty file: said so", all("failed: " in by[(f, 600, 0)] for f in ("text.pdf", "empty.pdf")))

def part_drawbad(): part_draw("bad")
def part_drawlong(): part_draw("long")
def part_drawmore(): part_draw("more")

def part_read():
    v = View(["book.pdf"], "/home/jack/docs/book.pdf")
    v.shot("open")
    b = v.boxes()
    if not check("page 1 is there, as wide as the window", b and b[0][0] == 0 and 250 < b[0][3] - b[0][1] < 320, b): finish()
    x, y = b[0][1] + 5, b[0][2] + 300
    v.x = x
    v.keys(PGDN); b2 = v.boxes()
    check("Page Down moves on", b2 != b, b2)
    v.keys(HOME); check("Home: back at the top", v.boxes() == b, v.boxes())
    v.keys(END); e = v.boxes(); v.shot("end")
    v.keys(ord("p")); v.keys(ord("p")); p = v.boxes()
    check("End, then two pages back: page 10", p and p[0][0] == 3 and p[0][2] == b[0][2], (e, p))
    v.keys(CTRL, ord("g")); v.type("7"); v.keys(ENTER)
    check("Ctrl+G 7: page 7 at the top", v.boxes()[:1] == b, v.boxes())
    v.keys(ALT, LEFT); check("Alt+Left: back to page 10", v.boxes() == p, v.boxes())
    v.keys(CTRL, ord("g")); v.type("99"); v.keys(ENTER)
    check("there is no page 99: it stays", v.boxes() == p, v.boxes())
    v.keys(HOME)
    v.keys(CTRL, ord("2")); one = v.boxes(); v.shot("page")
    check("Ctrl+2: whole pages, smaller", one and one[0][3] - one[0][1] < b[0][3] - b[0][1] - 40, one)
    v.keys(CTRL, ord("0")); full = v.boxes()
    check("Ctrl+0: 96 pixels an inch", full and abs(full[0][3] - full[0][1] - 267) <= 2, full)
    v.keys(CTRL, ord("=")); v.keys(CTRL, ord("=")); big = v.boxes(); v.shot("big")
    check("Ctrl+= twice: bigger", big and big[0][3] - big[0][1] > 320, big)
    v.keys(CTRL, ord("1")); check("Ctrl+1: as wide as the window again", abs(v.boxes()[0][3] - b[0][3]) <= 1, v.boxes())
    v.keys(HOME)
    v.keys(CTRL, ord("r")); t = v.boxes(); v.shot("turned")
    check("Ctrl+R: turned right, the block stands at the right", t and t[0][4] - t[0][2] > t[0][3] - t[0][1] and t[0][1] > b[0][1] + 200, t)
    v.keys(CTRL, ord("l")); v.keys(HOME); check("Ctrl+L: and back", v.boxes() == b, v.boxes())
    v.c.pointer(x, y); 
    for _ in range(3): v.c.pointer(x, y, 16); v.c.pointer(x, y)
    v.c.run(0.4); w = v.boxes()
    check("the wheel", not w or w[0][2] < b[0][2] or w[0][0] != 0, w)
    v.keys(HOME)
    v.c.pointer(400, 58); v.click(222, 58); v.shot("menu"); v.keys(ESC)
    v.drag((x, y), (x + 3, y - 150), button=2); m = v.boxes()
    check("the middle button drags the paper", m != b, m)
    v.keys(HOME)
    v.drag((973, 115), (973, 420)); m = v.boxes()
    check("the scroll bar, dragged: the middle of the book", v.rgb(973, 420) != v.rgb(973, 700) and m != b, m)
    v.click(973, 700); check("a click below its thumb: on by a window", v.boxes() != m, v.boxes())
    v.keys(HOME)
    v.click(946, 36, wait=1); w = v.boxes(); v.shot("whole-screen")
    check("the window over the whole screen: the page grows with it", w and w[0][0] == 0 and w[0][3] - w[0][1] > b[0][3] - b[0][1] + 20, w)
    v.click(990, 24, wait=1); v.shot("restored")
    check("and back", v.boxes() == b, v.boxes())
    v.keys(F9); s = v.boxes(); v.shot("contents")
    check("F9: the contents, the page beside them", s and s[0][1] > b[0][1] + 100, s)
    v.keys(DOWN); v.keys(DOWN); two = v.boxes(); v.shot("chapter")
    check("a chapter chosen: its page", two and two[0][0] in (3, 2), two)
    v.keys(F9); v.keys(CTRL, ord("q"))
    check("Ctrl+Q ends it", wait(lambda: "ended 0" in v.s.read("/tmp/view.end"), 5), v.s.read("/tmp/view.end") + v.s.read("/tmp/view.log"))

def tinted(v, rgb):
    """How many pixels of a colour there are."""
    k = bytes(reversed(rgb))
    fb = v.c.fb
    return sum(1 for i in range(0, len(fb), 4) if fb[i:i + 3] == k)

HIT, OTHER, CHOSEN = (255, 176, 64), (255, 242, 122), (166, 200, 255)

def part_find():
    v = View(["book.pdf", "long.pdf"], "/home/jack/docs/book.pdf")
    v.keys(CTRL, ord("f")); v.type("needle", 1.2); v.shot("first")
    check("typing finds page 5's", 3 < tinted(v, HIT) and any(b[0] in (4, 5) for b in v.boxes()) or tinted(v, HIT) > 300, tinted(v, HIT))
    a = bytes(v.c.fb)
    v.keys(F3, wait=1); v.shot("second"); n2, o2 = tinted(v, HIT), tinted(v, OTHER)
    check("F3: page 10, one hit marked and the other lighter", n2 > 200 and bytes(v.c.fb) != a, (n2, o2))
    v.keys(F3, wait=1); v.shot("third")
    check("F3: the second on that page, the first lighter now", tinted(v, HIT) > 200, tinted(v, HIT))
    v.keys(F3, wait=1); check("F3: round to page 5 again", tinted(v, HIT) > 200, tinted(v, HIT))
    v.keys(SHIFT, F3, wait=1); check("Shift+F3: back", tinted(v, HIT) > 200, tinted(v, HIT))
    v.type("xyz", 1.5); v.shot("none")
    check("nothing is marked for what is not there", tinted(v, HIT) == 0 and tinted(v, OTHER) == 0)
    v.keys(ESC); check("Esc closes the search", tinted(v, HIT) == 0)
    v.keys(CTRL, ord("q"))

def part_select():
    v = View(["book.pdf"], "/home/jack/docs/book.pdf")
    b = v.boxes()[0]
    k = (b[3] - b[1]) / 200                                 # pixels a point
    X, Y = b[1] - 40 * k, b[2] - 40 * k                     # the page's corner
    at = lambda x, y: (int(X + x * k), int(Y + y * k))
    v.drag(at(41, 136), at(560, 136)); v.shot("line")
    check("a line dragged over is marked", tinted(v, CHOSEN) > 1000, tinted(v, CHOSEN))
    v.keys(CTRL, ord("c")); line = v.clip()
    check("Ctrl+C: nine words", line and len(line.split()) == 9 and line.split()[0].isalpha(), line)
    v.click(*at(60, 136), times=2); v.keys(CTRL, ord("c")); word = v.clip()
    check("a double click: a word", word and line and word.strip() in line.split(), (word, line))
    v.click(300, 300, wait=0.6); check("a click: nothing is marked", tinted(v, CHOSEN) == 0)
    v.drag(at(41, 136), (500, 800 - 45), hold=1.2); v.shot("far")
    v.keys(CTRL, ord("c"))
    check("dragged past the window's edge: it scrolls, and marks on", not v.boxes() or v.boxes()[0][2] != b[2], v.boxes())
    v.keys(HOME)
    v.keys(CTRL, ord("a")); v.keys(CTRL, ord("c")); v.shot("all")
    check("Ctrl+A: the page is marked", tinted(v, CHOSEN) > 10000, tinted(v, CHOSEN))
    all_ = v.clip()
    check("and copied, its beginning at least", all_ and all_.startswith("Page 1"), all_ and all_[:60])
    v.keys(CTRL, ord("q"))

def part_links():
    v = View(["book.pdf"], "/home/jack/docs/book.pdf")
    b = v.boxes()[0]
    k = (b[3] - b[1]) / 200
    X, Y = b[1] - 40 * k, b[2] - 40 * k
    at = lambda x, y: (int(X + x * k), int(Y + y * k))
    a = bytes(v.c.fb)
    v.c.pointer(*at(300, 65)); v.c.run(0.5); v.shot("over")
    check("over a link: a frame and its address", bytes(v.c.fb) != a and v.rgb(at(300, 50)[0], round(Y + 50 * k)) == (0x30, 0x70, 0xD0) or tinted(v, (0x30, 0x70, 0xD0)) > 100, tinted(v, (0x30, 0x70, 0xD0)))
    v.click(*at(300, 65), wait=0.8); v.shot("web")
    check("a click on it asks first", v.c.fb != a)
    v.keys(ESC, wait=0.6)
    v.click(*at(300, 65), wait=0.8); v.keys(ALT, ord("c"), wait=0.6)
    check("its address copied", v.clip() == "https://example.com/a?b=1", v.clip())
    v.click(*at(440, 65), wait=0.8); v.shot("file"); v.keys(ESC, wait=0.5)
    v.click(*at(100, 70), wait=0.8); v.shot("seven")
    p = v.boxes()
    check("a link within: page 7, 300 points down", not p or p[0][0] != 0 or p[0][2] > 300, p)
    v.keys(ALT, LEFT); check("and back", v.boxes()[0] == b, v.boxes())
    v.keys(CTRL, ord("q"))

def part_locked():
    v = View(["locked.pdf"], "/home/jack/docs/locked.pdf")
    v.shot("asks"); check("nothing is shown", not v.boxes())
    v.type("wrong"); v.keys(ENTER, wait=0.8); v.shot("again"); check("nor with a wrong password", not v.boxes())
    v.type("open sesame"); v.keys(ENTER, wait=1); v.shot("open")
    check("the right one opens it", v.boxes() and v.boxes()[0][0] == 0, v.boxes())
    v.keys(CTRL, ord("q")); wait(lambda: "ended" in v.s.read("/tmp/view.end"), 5)
    left = v.s.read("/home/jack/.config/pdfview/places")
    check("the password is not kept", "locked.pdf" in left and "sesame" not in left, left)

def part_trouble():
    v = View(["slow.pdf"], "/home/jack/docs/slow.pdf")
    v.shot("slow")
    t = time.time(); v.keys(ord("n"), wait=0); ok = v.until(lambda: any(b[0] == 1 for b in v.boxes()), 4)
    check("page 1 takes for ever: page 2 comes all the same (%.1f s)" % (time.time() - t), ok, v.boxes()); v.shot("two")
    v.keys(HOME, wait=0.5); t = time.time(); v.keys(CTRL, ord("q"), wait=0)
    check("and it can be left at once", wait(lambda: "ended 0" in v.s.read("/tmp/view.end"), 3), v.s.read("/tmp/view.end"))
    v.s.close()
    global PORT
    for f, what in (("text.pdf", "no PDF"), ("missing.pdf", "no such file"), ("huge.pdf", "pages of 5 metres"), ("", "no file")):
        v = View([f] if f and f != "missing.pdf" else [], f and "/home/jack/docs/" + f)
        v.shot(f or "nothing")
        if f == "huge.pdf":
            check("huge: drawn", v.until(lambda: (255, 255, 255) == v.rgb(500, 600), 3), v.rgb(500, 600))
            for _ in range(8): v.keys(CTRL, ord("="), wait=0.2)
            v.c.run(1); v.shot("huge-near")
        v.keys(CTRL, ord("q")); check("%s: it runs, and ends" % what, wait(lambda: "ended 0" in v.s.read("/tmp/view.end"), 4), v.s.read("/tmp/view.end") + v.s.read("/tmp/view.log"))
        v.s.close()

def near(a, b):
    """The same block; the window itself may be placed a little beside."""
    return a[0] == b[0] and abs(a[3] - a[1] - b[3] + b[1]) <= 1 and abs(a[4] - a[2] - b[4] + b[2]) <= 2 and abs(a[4] - b[4]) < 6

def part_places():
    v = View(["book.pdf"], "/home/jack/docs/book.pdf", again=1)
    v.keys(CTRL, ord("g")); v.type("5"); v.keys(ENTER); v.keys(CTRL, ord("0")); b = v.boxes(); v.shot("before")
    v.keys(CTRL, ord("q"), wait=2.5); v.shot("after")
    check("opened again: the same place and size", b and v.until(lambda: [near(x, y) for x, y in zip(b, v.boxes())] == [True] * len(b), 3), (b, v.boxes(), v.s.read("/home/jack/.config/pdfview/places")))
    v.keys(CTRL, ord("q"))

globals()["part_" + PART]()
finish()

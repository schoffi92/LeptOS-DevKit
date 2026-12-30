"""test_viewer.py - vncview, the LeptOS program itself: one simulated LeptOS
(there) runs vncd, a second one (here) the viewer, and a vncd of its own
through which rfb.py types, clicks and looks."""
import atexit, os, signal, socket, subprocess, sys, time
from simrun import *
from rfb import Client

PART = sys.argv[1]
PORT = int(sys.argv[2])

sims = []
signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))   # (a timeout: the machines end too)
atexit.register(lambda: [s.close() for s in sims])
def machine(name, port, screen, then="", uid=1000, vncd=""):
    """vncd and the desk, then the shell commands in then."""
    s = Sim("viewer-%s-%s" % (PART, name), screen)
    sims.append(s)
    open(s.root + "/tmp/pw", "w").write("secret99\nwatch123\n")
    s.run("%s & %s < /tmp/pw > /tmp/pw.log; %s > /tmp/vncd.log 2>&1 & sleep 2; %s sleep 1000" % (
        s.lept("desk", uid=1000), s.lept("vncpasswd"), s.lept("vncd", "-p %d %s" % (port, vncd)), then))
    ok = wait(lambda: "listening" in s.read("/tmp/vncd.log") and "ready" in s.read("/tmp/desk.log"), 15)
    if not check("the LeptOS %s runs" % name, ok, s.read("/tmp/vncd.log") + s.read("/tmp/pw.log")): finish()
    return s
def finish():
    for s in sims: s.close()
    done()
def keys(ev): return [tuple(int(x, 16) for x in e.split()[1:]) for e in ev if e.startswith("key ")]
def mice(ev): return [tuple(int(x) for x in e.split()[1:]) for e in ev if e.startswith("mouse ")]
def typed(ev): return "".join(chr(k[3]) for k in keys(ev) if k[2] and k[3])

def find(big, small):
    """Where small's picture is in big's, exactly: (x, y) or None."""
    strip = lambda c: bytes(b for i, b in enumerate(c.fb) if i % 4 != 3)
    a, b = strip(big), strip(small)
    row = 260 * small.w * 3                     # a row with art in it
    at = -1
    while (at := a.find(b[row:row + small.w * 3], at + 1)) >= 0:
        if at % 3: continue
        x, y = at // 3 % big.w, at // 3 // big.w - 260
        if x + small.w > big.w or y < 0 or y + small.h > big.h: continue
        if all(a[((y + r) * big.w + x) * 3:][:small.w * 3] == b[r * small.w * 3:][:small.w * 3] for r in range(small.h)): return x, y
    return None

def shot(c, name):
    """The client's picture as a file, to look at."""
    with open(os.path.join(WORK, "viewer-%s-%s.ppm" % (PART, name)), "wb") as f:
        f.write(b"P6 %d %d 255\n" % (c.w, c.h) + b"".join(bytes((c.fb[i + 2], c.fb[i + 1], c.fb[i])) for i in range(0, len(c.fb), 4)))

def text(c, s):
    for ch in s: c.tap(ord(ch)); time.sleep(0.004)

def part_use():
    there = machine("there", PORT, "800x600")
    here = machine("here", PORT + 10, "1280x800", there.lept("vncview", "--encodings zrle", uid=1000) + " > /tmp/view.log 2>&1; echo ended $? > /tmp/view.end;")
    there.do("art"); there.do("clipset from there")
    look = Client(PORT, "secret99", (Client.RAW, Client.SIZE, Client.CURSOR)); look.ask(0)            # what it should show
    me = Client(PORT + 10, "secret99"); me.ask(0)
    look.run(1.5); me.run(2.5)
    shot(me, "form")
    text(me, "127.0.0.1::%d" % PORT); me.tap(0xFF0D); me.run(1.5)
    shot(me, "password")
    text(me, "secret99"); me.tap(0xFF0D)
    there.events()
    at = []
    ok = me.run(6, lambda: at.append(find(me, look)) or at[-1])
    shot(me, "picture")
    if not check("server typed, password typed: the other screen, pixel for pixel", ok, here.read("/tmp/view.log")): finish()
    X, Y = at[-1]
    print("      its picture is at %d,%d" % (X, Y))
    recent = here.read("/home/jack/.config/vncview/recent")
    check("the server is remembered, the password is not", recent == "127.0.0.1::%d\n" % PORT, recent)
    # the pointer
    there.events()
    bad = []
    for x, y in ((100, 100), (101, 230), (333, 257), (499, 399), (250, 111)):
        me.pointer(X + x, Y + y); me.run(0.12)
        got = [m[1:3] for m in mice(there.events()) if m[0] == 0]
        if not got or got[-1] != (x, y): bad.append((x, y, got[-1:]))
    check("the pointer is on the same pixel there", not bad, bad)
    for vnc, lept in ((1, 1), (2, 4), (4, 2)):
        me.pointer(X + 300, Y + 300, vnc); me.run(0.1); me.pointer(X + 300, Y + 300); me.run(0.1)
        got = [m for m in mice(there.events()) if m[0] in (1, 2)]
        check("button %d" % vnc, [m[0] for m in got] == [1, 2] and got[0][3] == lept and got[1][3] == 0, got)
    me.pointer(X + 300, Y + 300, 8); me.pointer(X + 300, Y + 300); me.run(0.2)
    up = [m[5 - 1] for m in mice(there.events()) if m[0] == 3]
    me.pointer(X + 300, Y + 300, 16); me.pointer(X + 300, Y + 300); me.run(0.2)
    down = [m[5 - 1] for m in mice(there.events()) if m[0] == 3]
    check("the wheel, both ways", len(up) == 1 and len(down) == 1 and up[0] == -down[0] != 0, (up, down))
    # the keyboard
    chars = "".join(map(chr, range(0x20, 0x7F)))
    text(me, chars); me.run(0.3)
    got = typed(there.events(0.25))
    check("all 95 characters", got == chars, got)
    for s in (0xFF0D, 0xFF1B, 0xFF51, 0xFFC2, 0xFF09): me.tap(s); me.run(0.05)
    got = [k[:3] for k in keys(there.events(0.15))]
    want = [k + (d,) for k in ((0x1C, 0), (1, 0), (0x4B, 1), (0x3F, 0), (0x0F, 0)) for d in (1, 0)]
    check("Enter, Esc, Left, F5, Tab", got == want, got)
    me.tap(0xFFE3, ord("c")); me.run(0.1)
    got = [k[:3] for k in keys(there.events(0.15))]
    check("Ctrl+C", got == [(0x1D, 0, 1), (0x2E, 0, 1), (0x2E, 0, 0), (0x1D, 0, 0)], got)
    # the menu
    me.tap(0xFFC5); me.run(0.4)
    shot(me, "menu")
    me.tap(0xFF54); me.tap(0xFF0D); me.run(0.4)
    got = [k[:3] for k in keys(there.events(0.15))]
    check("F8, Down, Enter: Ctrl+Alt+Del is sent, and nothing else", got == [(0x1D, 0, 1), (0x38, 0, 1), (0x53, 1, 1), (0x53, 1, 0), (0x38, 0, 0), (0x1D, 0, 0)], got)
    # the clipboard
    here.events(); here.do("clipget"); got = [e for e in here.events() if e.startswith("clip ")]
    there.do("clipset t\u0171zfal \u20ac"); me.run(1.5)
    here.do("clipget"); got = [e for e in here.events() if e.startswith("clip ")]
    check("text copied there can be pasted here", got == ["clip 11 t\u0171zfal \u20ac"], got)
    here.do("clipset \u00e1rv\u00edz here"); time.sleep(0.2)
    me.pointer(120, 300, 1); me.pointer(120, 300); me.run(0.3)      # to another window, and back
    me.pointer(X + 300, Y + 300, 1); me.pointer(X + 300, Y + 300); me.run(0.5)
    there.do("clipget"); got = [e for e in there.events() if e.startswith("clip ")]
    check("text copied here can be pasted there", got == ["clip 12 \u00e1rv\u00edz here"], got)
    # a change, and another size
    there.do("rect 10 10 50 50 FF00FF")
    check("a change there is seen here", me.run(2, lambda: me.pixel(X + 120, Y + 120) == 0xFF00FF))
    t = []
    for i in range(10):
        c = 0x800000 + i * 0x1111; s = time.time(); there.do("rect 10 10 50 50 %06X" % c)
        me.run(2, lambda: me.pixel(X + 120, Y + 120) == c); t.append(time.time() - s); me.run(0.05)
    check("10 changes, each within 0.5 s", max(t) < 0.5, t)
    print("      a change is seen after %.0f ms (median, through both servers)" % (sorted(t)[5] * 1000))
    # a held key when the focus goes
    me.key(ord("h"), 1); me.run(0.2); there.events()
    me.pointer(120, 300, 1); me.pointer(120, 300); me.run(0.5)
    check("a key held when the window loses the keyboard is let go there", (0x23, 0, 0) in [k[:3] for k in keys(there.events(0.15))])
    me.key(ord("h"), 0)
    # the server goes
    os.kill(there.pid("vncd"), signal.SIGTERM); me.run(1.5)
    shot(me, "gone")
    check("the viewer outlives the server", here.pid("vncview") != 0 and "ended" not in here.read("/tmp/view.end"))
    me.tap(0xFF0D); me.run(0.8); shot(me, "again")
    me.tap(0xFF1B)
    check("after the message the form is back, and Esc ends it", wait(lambda: "ended 0" in here.read("/tmp/view.end"), 4), here.read("/tmp/view.end"))

LOSSLESS = ("raw", "copyrect hextile", "zlib", "zlibhex", "zrle", "corre", "rre")
def part_encodings():
    there = machine("there", PORT, "800x600")
    run = "".join("%s > /tmp/view.%d 2>&1; " % (there.lept("vncview", "--passwd /etc/vncd/passwd --encodings \"%s\" 127.0.0.1::%d" % (e, PORT)), i)
                  for i, e in enumerate(LOSSLESS + ("tight",)))
    here = machine("here", PORT + 10, "1280x800", run)
    there.do("art")
    look = Client(PORT, "secret99", (Client.RAW, Client.SIZE, Client.CURSOR)); look.ask(0); look.run(1)
    me = Client(PORT + 10, "secret99"); me.ask(0)
    where = None
    for i, e in enumerate(LOSSLESS):
        at = []
        ok = me.run(6, lambda: at.append(find(me, look)) or at[-1])
        where = at[-1] or where
        log = there.read("/tmp/vncd.log")
        check("%s: pixel for pixel" % e, ok, here.read("/tmp/view.%d" % i))
        if not ok: shot(me, e.replace(" ", "-"))
        pid = here.pid("vncview")
        if pid: os.kill(pid, signal.SIGKILL)
        me.run(1.5, lambda: not find(me, look) if where else True)
    if where:
        me.run(3)
        shot(me, "tight")
        row = bytes(look.fb[7 * look.w * 4:8 * look.w * 4])     # "LeptOS" at the top: two colours, no JPEG
        X, Y = next(((x, y - 7) for y in range(20, me.h) for x in [bytes(me.fb[y * me.w * 4:][:me.w * 4]).find(row) // 4] if x >= 0), (0, 0))
        check("tight: the window is there", Y > 0); worst = total = 0
        for y in range(100, 400, 3):            # the gradient (the noise is JPEG's worst case)
            for x in range(105, 225, 3):
                a, b = me.pixel(X + x, Y + y), look.pixel(x, y)
                d = max(abs((a >> s & 255) - (b >> s & 255)) for s in (0, 8, 16)); worst = max(worst, d); total += d
        check("tight, with JPEG: the gradient is close", worst <= 24 and total / 4000 < 4, (worst, total / 4000))
    v = here.pid("vncview")
    if v: os.kill(v, signal.SIGKILL)

def part_scaled():
    there = machine("there", PORT, "1024x768")
    here = machine("here", PORT + 10, "640x480", there.lept("vncview", "--passwd /etc/vncd/passwd 127.0.0.1::%d" % PORT) + " > /tmp/view.log 2>&1;")
    there.do("fill C02040")
    me = Client(PORT + 10, "secret99"); me.ask(0)
    red = lambda: [(i // 4 % me.w, i // 4 // me.w) for i in range(0, len(me.fb), 4) if me.fb[i:i + 3] == b"\x40\x20\xc0"]
    ok = me.run(6, lambda: len(red()) > 5000)
    me.run(0.5); shot(me, "scaled")
    if not check("a larger screen is scaled to fit", ok, here.read("/tmp/view.log")): return
    r = red(); x0, x1, y0, y1 = min(p[0] for p in r), max(p[0] for p in r), min(p[1] for p in r), max(p[1] for p in r)
    k = 400 / (x1 - x0 + 1)
    check("... in proportion", abs((y1 - y0 + 1) * k - 300) < 4 and k > 1.6, (x0, x1, y0, y1))
    there.events(); bad = []
    for fx, fy in ((0.1, 0.1), (0.5, 0.5), (0.9, 0.3), (0.25, 0.8)):
        x, y = x0 + int(fx * (x1 - x0)), y0 + int(fy * (y1 - y0))
        me.pointer(x, y); me.run(0.15)
        got = [m[1:3] for m in mice(there.events()) if m[0] == 0][-1:]
        want = (100 + (x - x0 + .5) * k, 100 + (y - y0 + .5) * k)
        if not got or abs(got[0][0] - want[0]) > 3 or abs(got[0][1] - want[1]) > 3: bad.append((want, got))
    check("... and the pointer is where it looks to be", not bad, bad)
    there.do("rect 100 100 200 100 00FF00")
    mid = (int(x0 + 200 / k), int(y0 + 150 / k))
    check("a change is painted in its place", me.run(3, lambda: me.pixel(*mid) == 0xFF00), hex(me.pixel(*mid)))
    # actual size: the pointer pulls the picture
    me.tap(0xFFC5); me.run(0.3)
    for _ in range(6): me.tap(0xFF54); me.run(0.05)
    shot(me, "menu"); me.tap(0xFF0D); me.run(0.5)
    me.pointer(x0, y0); me.run(0.7); shot(me, "actual")
    n = len(red())
    check("actual size, from the menu: one to one", n > 1.5 * len(r), (n, len(r)))
    there.do("mode 800 600"); me.run(1.5)
    check("it survives a new size there", here.pid("vncview") != 0, here.read("/tmp/view.log"))
    shot(me, "resized")

class Ssh:
    """This machine's sshd (OpenSSH), run as you on a port of its own with
    keys of its own, and what a simulated LeptOS needs to go through it:
    dbclient, the Dropbear port's own LeptOS program."""
    def __init__(self):
        import getpass, shutil
        self.sshd, self.db = shutil.which("sshd") or "/usr/sbin/sshd", os.path.join(DK, "ports/dropbear/build/dbclient")
        if not (os.path.exists(self.sshd) and shutil.which("ssh-keygen") and os.path.exists(self.db)):
            print("SKIP: needs OpenSSH's server, and ../../dropbear/build.sh run"); sys.exit(0)
        self.W, self.port, self.p = os.path.join(WORK, "ssh-" + PART), PORT + 20, None
        self.to = "%s@127.0.0.1/%d::" % (getpass.getuser(), self.port)
        shutil.rmtree(self.W, ignore_errors=True); os.mkdir(self.W, 0o700)
        for k in ("host", "host2", "user", "other"):
            subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", self.W + "/" + k], check=True)
        shutil.copy(self.W + "/user.pub", self.W + "/allowed")
    def key(self, name): return open(self.W + "/%s.pub" % name).read().split()[1]
    def start(self, host="host"):
        # the banner is a server's joke: it must not look like dbclient's question
        open(self.W + "/banner", "w").write("Do you want to continue connecting? (y/n) \n")
        open(self.W + "/conf", "w").write("".join(l + "\n" for l in (
            "HostKey %s/%s" % (self.W, host), "AuthorizedKeysFile %s/allowed" % self.W, "Banner %s/banner" % self.W,
            "ListenAddress 127.0.0.1:%d" % self.port, "StrictModes no", "UsePAM no", "PasswordAuthentication no", "PidFile none")))
        self.p = subprocess.Popen([self.sshd, "-D", "-e", "-f", self.W + "/conf"], stderr=open(self.W + "/sshd.log", "a"), start_new_session=True)
        def up():
            try: socket.create_connection(("127.0.0.1", self.port), 1).close(); return True
            except OSError: return False
        if not check("sshd runs (%s)" % host, wait(up, 5), open(self.W + "/sshd.log").read()[-300:]): finish()
    def stop(self):
        """It and its connections: its descendants, no other sshd."""
        if not self.p: return
        kids, new = [], [str(self.p.pid)]
        while new:
            new = subprocess.run(["pgrep", "-P", ",".join(new)], capture_output=True, text=True).stdout.split()
            kids += new
        for k in kids:
            try: os.kill(int(k), signal.SIGKILL)
            except OSError: pass
        self.p.kill(); self.p.wait(); self.p = None
    def equip(self, s, known=None):
        """dbclient, and keys in /tmp; known: a host key jack knows already."""
        import shutil
        os.makedirs(s.root + "/apps/dropbear/bin")
        shutil.copy(self.db, s.root + "/apps/dropbear/bin/dbclient"); os.chmod(s.root + "/apps/dropbear/bin/dbclient", 0o755)
        for k in ("user", "other"): to_dropbear(self.W + "/" + k, s.root + "/tmp/key." + k)
        shutil.copy(self.W + "/user", s.root + "/tmp/key.openssh"); os.chmod(s.root + "/tmp/key.openssh", 0o644)
        if known: open(s.root + "/tmp/known", "w").write("127.0.0.1 ssh-ed25519 %s\n" % self.key(known))
SSH_HOME = "mkdir /home/jack/.ssh; [ -e /tmp/known ] && cp /tmp/known /home/jack/.ssh/known_hosts && chown jack /home/jack/.ssh/known_hosts; chown jack /home/jack/.ssh; "
GATE = "while [ ! -e /tmp/go%s ]; do sleep 0.2; done; "

def part_ssh():
    """Through SSH, from the form to Disconnect."""
    ssh = Ssh(); atexit.register(ssh.stop); ssh.start()
    there = machine("there", PORT, "800x600", vncd="--no-password")
    log = there.read("/tmp/vncd.log")
    check("vncd --no-password says so, and is for this machine only", "this machine only), without a password" in log, log)
    try: Client(PORT, None, source="127.0.0.2"); got = "let in"
    except OSError as e: got = "closed"
    log = there.read("/tmp/vncd.log")
    check("... whoever calls from another address is refused", got == "closed" and "127.0.0.2: refused" in log and "127.0.0.2: logged in" not in log, (got, log))
    look = Client(PORT, None, (Client.RAW, Client.SIZE, Client.CURSOR)); look.ask(0)
    here = machine("here", PORT + 10, "1280x800", SSH_HOME + GATE % "" + there.lept("vncview", "--encodings zrle", uid=1000) + " > /tmp/view.log 2>&1; echo ended $? > /tmp/view.end; ")
    ssh.equip(here); open(here.root + "/tmp/go", "w").close()
    there.do("art"); look.run(1)
    me = Client(PORT + 10, "secret99"); me.ask(0); me.run(2)
    known = lambda: here.read("/home/jack/.ssh/known_hosts")
    text(me, ssh.to + str(PORT)); me.run(0.3); shot(me, "form"); me.tap(0xFF0D); me.run(0.8); shot(me, "nokey")
    check("no key: no dbclient is started", not here.pid("dbclient"))
    me.tap(0xFF0D); me.run(0.4)
    to_dropbear(ssh.W + "/user", here.root + "/home/jack/.ssh/id_dropbear")
    me.tap(0xFF0D); me.run(2.0); shot(me, "hostkey")
    print("      the server's: " + subprocess.run(["ssh-keygen", "-lf", ssh.W + "/host.pub"], capture_output=True, text=True).stdout.split()[1])
    check("an unknown server: it waits for the answer", here.pid("dbclient") != 0 and known() == "", known())
    me.tap(0xFF0D); me.run(0.8); shot(me, "again")
    check("... Enter does not trust it: dbclient is gone, nothing is kept, the form is back", not here.pid("dbclient") and known() == "" and here.pid("vncview") != 0, known())
    me.tap(0xFF0D); me.run(2.0); me.tap(0xFFE9, ord("t"))        # Alt+T: Trust it
    there.events(); at = []
    ok = me.run(8, lambda: at.append(find(me, look)) or at[-1]); shot(me, "picture")
    if not check("trusted: the other screen, pixel for pixel, and no password asked", ok, here.read("/tmp/view.log")): return
    X, Y = at[-1]
    check("the server's key is kept", known().split() == ["127.0.0.1", "ssh-ed25519", ssh.key("host")], known())
    recent = here.read("/home/jack/.config/vncview/recent")
    check("the server is remembered, with the key's file", recent == "%s%d\t~/.ssh/id_dropbear\n" % (ssh.to, PORT), recent)
    me.pointer(X + 250, Y + 111); me.run(0.3); me.pointer(X + 333, Y + 257, 1); me.pointer(X + 333, Y + 257); me.run(0.4)
    ev = mice(there.events()); check("the pointer and a click arrive", ev and ev[-1][:3] == (2, 333, 257), ev[-3:])
    chars = "".join(map(chr, range(0x20, 0x7F))); text(me, chars); me.run(0.6)
    got = typed(there.events(0.4)); check("all 95 characters", got == chars, got)
    t = []
    for i in range(10):
        c = 0x800000 + i * 0x1111; s = time.time(); there.do("rect 10 10 50 50 %06X" % c)
        me.run(2, lambda: me.pixel(X + 120, Y + 120) == c); t.append(time.time() - s); me.run(0.05)
    check("10 changes, each within 0.5 s", max(t) < 0.5, t)
    print("      a change is seen after %.0f ms (median)" % (sorted(t)[5] * 1000))
    there.do("art"); look.run(0.5)
    check("the whole picture again", me.run(4, lambda: find(me, look)))
    check("dbclient runs meanwhile", here.pid("dbclient") != 0)
    me.tap(0xFFC5); me.run(0.4); me.tap(0xFF52); me.tap(0xFF0D)      # the menu's last: Disconnect
    check("Disconnect ends the viewer and dbclient", wait(lambda: "ended 0" in here.read("/tmp/view.end"), 4) and wait(lambda: not here.pid("dbclient"), 2),
          (here.read("/tmp/view.end"), here.pid("dbclient")))

def part_sshbad():
    """SSH that does not work out: a message each time, and no dbclient left."""
    ssh = Ssh(); atexit.register(ssh.stop); ssh.start()
    tries = (("other", PORT), ("user", 1), ("user", PORT), ("openssh", PORT), ("none", PORT))
    here = machine("here", PORT + 10, "1280x800", GATE % "" + SSH_HOME + "".join(
        "%s > /tmp/try.%d 2>&1; echo ended $? >> /tmp/try.%d; %s" % ("/bin/leptrun -u 1000 %s/lib %s/vncview --key /tmp/key.%s %s%d" % (DK, BIN, k, ssh.to, p), i, i,
                                                                    GATE % "2" if i == 1 else "") for i, (k, p) in enumerate(tries)))
    ssh.equip(here, "host"); open(here.root + "/tmp/go", "w").close()
    me = Client(PORT + 10, "secret99"); me.ask(0)
    def attempt(i, what, *words):
        f = "/tmp/try.%d" % i
        me.run(12, lambda: any(w in here.read(f) for w in ("vncview: ", "ended")))
        me.run(0.4); shot(me, "try%d" % i); o = here.read(f); end = time.time() + 5
        left = here.pid("dbclient") if "ended" not in o else 0
        while "ended" not in here.read(f) and time.time() < end: me.tap(0xFF1B); me.run(0.4)
        check(what, all(w in o for w in words) and not left and "ended" in here.read(f), (o, left))
        if o: print("      " + o.splitlines()[0])
    attempt(0, "a key that the server does not know", "does not let", "authorized_keys")
    attempt(1, "nothing on the VNC port", "nothing answers on port 1 ")
    ssh.stop(); ssh.start("host2"); open(here.root + "/tmp/go2", "w").close()
    attempt(2, "the server's key has changed: refused", "another SSH key than before")
    known = here.read("/home/jack/.ssh/known_hosts")
    check("... and the kept key stays", known.split()[2] == ssh.key("host") and len(known.splitlines()) == 1, known)
    attempt(3, "a key in OpenSSH's format: how to convert it", "dropbearconvert", "ended 2")
    attempt(4, "no key: how to make one", "dropbearkey", "ended 2")

def part_sshgone():
    """The SSH server goes in the middle; one that never answers; no Dropbear."""
    ssh = Ssh(); atexit.register(ssh.stop); ssh.start()
    there = machine("there", PORT, "800x600")
    there.do("art"); look = Client(PORT, "secret99", (Client.RAW, Client.SIZE, Client.CURSOR)); look.ask(0); look.run(1)
    v = there.lept("vncview", "--encodings zrle --key /tmp/key.user --passwd /tmp/passwd %s%d" % (ssh.to, PORT), uid=1000)
    here = machine("here", PORT + 10, "1280x800", GATE % "" + SSH_HOME + "cp /etc/vncd/passwd /tmp/passwd; chown jack /tmp/passwd; " +
                   "%s > /tmp/last 2>&1; echo ended $? >> /tmp/last; %s > /tmp/dead 2>&1; echo ended $? >> /tmp/dead; rm /apps/dropbear/bin/dbclient; %s > /tmp/none 2>&1; echo ended $? >> /tmp/none; " % (v, v, v))
    ssh.equip(here, "host"); open(here.root + "/tmp/go", "w").close()
    me = Client(PORT + 10, "secret99"); me.ask(0)
    ok = me.run(10, lambda: find(me, look)); shot(me, "known"); shot(look, "look")
    check("a server known already: no question; and the VNC password works through SSH", ok, here.read("/tmp/last"))
    ssh.stop(); me.run(8, lambda: "vncview: " in here.read("/tmp/last")); me.run(0.4); shot(me, "gone")
    o = here.read("/tmp/last"); check("the SSH server goes: a message", "ended:" in o and "SSH: " in o, o); print("      " + (o.splitlines() or [""])[0])
    dead = socket.socket(); dead.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); dead.bind(("127.0.0.1", ssh.port)); dead.listen(1)
    me.tap(0xFF0D); me.run(0.6); me.tap(0xFF1B); me.run(2.5)
    check("an SSH server that never answers: it waits", here.pid("dbclient") != 0 and "ended" not in here.read("/tmp/dead"), here.read("/tmp/dead"))
    me.tap(0xFF1B)
    check("... Esc gives up at once, and dbclient ends", wait(lambda: "ended 0" in here.read("/tmp/dead"), 3) and wait(lambda: not here.pid("dbclient"), 2), here.read("/tmp/dead"))
    me.run(6, lambda: "vncview: " in here.read("/tmp/none")); me.run(0.4); shot(me, "none")
    o = here.read("/tmp/none"); check("without Dropbear: a message", "Dropbear pack" in o, o)

def to_dropbear(key, out):
    """An unencrypted ed25519 key of ssh-keygen's, as dropbearconvert writes it."""
    import base64, struct
    b = base64.b64decode("".join(open(key).read().split("\n")[1:-2]))
    at = b.rindex(b"\0\0\0\x0bssh-ed25519") + 15          # the private part: public, private + public
    pub = b[at + 4:at + 36]; both = b[at + 40:at + 104]
    assert both[32:] == pub
    open(out, "wb").write(b"\0\0\0\x0bssh-ed25519" + struct.pack(">I", 64) + both)
    os.chmod(out, 0o644)

def part_errors():
    here = machine("here", PORT + 10, "1024x768")
    s = here
    def cli(args):
        s.close(); os.path.exists(s.root + "/tmp/o") and os.remove(s.root + "/tmp/o")
        s.run(s.lept("vncview", args) + " > /tmp/o 2>&1; echo ended $? >> /tmp/o; sleep 100")
        wait(lambda: "ended" in s.read("/tmp/o"), 8)
        return s.read("/tmp/o")
    o = cli("--help"); check("--help", "usage" in o and "ended 0" in o, o)
    for a in ("--nonsense", "box:x", "box::0", "box::70000", "a b", "me@", "@box", "me@box/0", "me@box/x:1", "me@-box", "-l@box", "me@box,box2", "me@a@b"):
        o = cli(a); check("vncview %s is refused" % a, "ended 2" in o, o)

def part_layouts():
    there = machine("there", PORT, "800x600")
    here = machine("here", PORT + 10, "1280x800", there.lept("vncview", "--passwd /etc/vncd/passwd 127.0.0.1::%d" % PORT) + " > /tmp/view.log 2>&1;")
    me = Client(PORT + 10, "secret99", (Client.RAW, Client.SIZE, Client.QEMU)); me.ask(0); me.run(3)
    sym = lambda c: ord(c) if ord(c) < 256 else 0x20AC if c == "\u20ac" else 0x1000000 | ord(c)
    for a, b, chars in (("de", "de", "azAZ1!\u00e4\u00d6\u00df@\u20ac{}[]\\|~\u00e9\u00f4"), ("hu", "hu", "zyZY0\u0151\u0171\u0170\u00ed@&#{}<>\u20ac"),
                        ("de", "us", "zyZY-_/?@{}[]#'\"\\~"), ("us", "de", "zyZY-_/?@{}[]#'\"\\"), ("us", "fr", "aqAQ1!mM.,;")):
        here.do("layout %s 0" % a); there.do("layout %s 0" % b); time.sleep(0.8); there.events()
        for c in chars: me.tap(sym(c)); time.sleep(0.01)
        me.run(0.3)
        got = typed(there.events(0.25))
        check("keyboard %s here, %s there: %s" % (a, b, chars), got == chars, got)
    here.do("layout us 0"); there.do("layout us 0"); time.sleep(0.8); there.events()
    me.qkey(ord("w"), 0x11, 1); me.run(1.0); me.qkey(ord("w"), 0x11, 0); me.run(0.2)
    got = [k[:3] for k in keys(there.events(0.15))]
    check("a held key goes down, repeats, goes up once", got[0] == (0x11, 0, 1) and got[-1] == (0x11, 0, 0) and got.count((0x11, 0, 0)) == 1 and len(got) > 4, got)

def part_watch():
    there = machine("there", PORT, "800x600")
    here = machine("here", PORT + 10, "1280x800", there.lept("vncview", "--view-only --encodings zrle --passwd /etc/vncd/passwd 127.0.0.1::%d" % PORT) + " > /tmp/view.log 2>&1;")
    there.do("art"); there.do("clipset theirs"); here.do("clipset ours")
    look = Client(PORT, "secret99", (Client.RAW, Client.SIZE, Client.CURSOR)); look.ask(0); look.run(1)
    me = Client(PORT + 10, "secret99"); me.ask(0); at = []
    if not check("--view-only: the picture comes", me.run(8, lambda: at.append(find(me, look)) or at[-1])): return
    X, Y = at[-1]; there.events()
    me.pointer(X + 200, Y + 200, 1); me.pointer(X + 210, Y + 210); text(me, "hello"); me.tap(0xFFC5); me.run(0.4)
    me.tap(0xFF54); me.tap(0xFF0D); me.run(0.4)         # the menu's Ctrl+Alt+Del
    ev = there.events()
    check("... but no key and no click goes there", not keys(ev) and not mice(ev), ev)
    there.do("clipget"); a = there.events(); here.do("clipget"); b = here.events()
    check("... and no clipboard, either way", "clip 6 theirs" in a and "clip 4 ours" in b, (a, b))

def part_bad():
    """Servers that misbehave: a message, never a crash; then the form again."""
    import socket, struct, threading
    up = b"RFB 003.008\n"
    name = struct.pack(">I", 1) + b"x"
    fmt = struct.pack(">BBBBHHHBBB3x", 32, 24, 0, 1, 255, 255, 255, 16, 8, 0)
    hello = lambda w, h: [up, b"\x01\x01", b"\0\0\0\0" + struct.pack(">HH", w, h) + fmt + name]
    rect = lambda x, y, w, h, e: struct.pack(">BxHHHHHi", 0, 1, x, y, w, h, e)
    cases = {
        "closes at once": [], "is no VNC server": [b"HTTP/1.1 400 Bad\r\n\r\n" * 3],
        "wants no known security": [up, b"\x01\x63"], "refuses": [up, b"\0" + struct.pack(">I", 7) + b"go away"],
        "has a screen of 65535x65535": hello(65535, 65535), "has a screen of 0x0": hello(0, 0),
        "draws outside its screen": hello(64, 64) + [rect(60, 60, 500, 500, 0) + b"\xff" * 100000],
        "copies from outside": hello(64, 64) + [rect(0, 0, 64, 64, 1) + struct.pack(">HH", 6000, 6000)],
        "sends an unknown encoding": hello(64, 64) + [rect(0, 0, 8, 8, 0x7777)],
        "sends an unknown message": hello(64, 64) + [b"\xee" * 64],
        "sends broken zlib": hello(64, 64) + [rect(0, 0, 64, 64, 16) + struct.pack(">I", 50) + b"\x99" * 50],
        "sends broken tight": hello(64, 64) + [rect(0, 0, 64, 64, 7) + b"\x90\x20" + b"\x99" * 64],
        "grows to 60000x60000": hello(64, 64) + [rect(0, 0, 60000, 60000, -223)],
        "says it has 2 GB of clipboard": hello(64, 64) + [struct.pack(">BxxxI", 3, 0x7FFFFFFF) + b"a" * 100],
        "sends broken UTF-8 clipboard": hello(64, 64) + [struct.pack(">Bxxxi", 3, -40) + struct.pack(">I", 0x10000001) + b"\x99" * 36],
    }
    if len(sys.argv) > 3: cases = {k: v for k, v in cases.items() if sys.argv[3] in k}
    def serve(l, parts):
        try:
            c, _ = l.accept(); c.settimeout(3)
            for i, p in enumerate(parts):
                c.sendall(p)
                if i < 3: c.recv(4096)          # its answer
            time.sleep(0.6)
            c.close()
        except OSError: pass
    ports, run = [], ""
    for i, (what, parts) in enumerate(cases.items()):
        l = socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); l.bind(("127.0.0.1", 0)); l.listen(1)
        threading.Thread(target=serve, args=(l, parts), daemon=True).start()
        ports.append(l)
        run += "%s > /tmp/bad.%d 2>&1; echo ended $? >> /tmp/bad.%d; " % ("/bin/leptrun %s/lib %s/vncview 127.0.0.1::%d" % (DK, BIN, l.getsockname()[1]), i, i)
    # and one that never answers, then a wrong password
    dead = socket.socket(); dead.bind(("127.0.0.1", 0)); dead.listen(1)
    run += "/bin/leptrun %s/lib %s/vncview 127.0.0.1::%d > /tmp/dead 2>&1; echo ended $? >> /tmp/dead; " % (DK, BIN, dead.getsockname()[1])
    run += "/bin/leptrun %s/lib %s/vncview 127.0.0.1::%d > /tmp/wrong 2>&1; echo ended $? >> /tmp/wrong; " % (DK, BIN, PORT + 10)
    here = machine("here", PORT + 10, "1024x768", run)
    me = Client(PORT + 10, "secret99"); me.ask(0)
    me.run(2)                                       # (the first starts late)
    for i, what in enumerate(cases):
        end = time.time() + 8; f = "/tmp/bad.%d" % i
        me.run(1.2)
        if i in (3, 7): shot(me, "bad%d" % i)
        while "\nended" not in "\n" + here.read(f) and time.time() < end:
            me.tap(0xFF1B); me.run(0.3)             # the message, then the form
        o = here.read(f)
        if "ended 0" not in o:
            shot(me, "stuck")
        check("a server that %s" % what, "ended 0" in o and "vncview: " in o, o)
        print("      " + o.splitlines()[0])
    me.run(1); shot(me, "dead"); me.tap(0xFF1B); me.run(0.6)
    check("a server that never answers: Esc gives up at once", "ended 0" in here.read("/tmp/dead"), here.read("/tmp/dead"))
    me.run(1.2); text(me, "nonsense"); me.tap(0xFF0D); me.run(2)
    shot(me, "wrong"); me.tap(0xFF1B); me.run(0.6); me.tap(0xFF1B)
    check("a wrong password: a message, the form", wait(lambda: "ended 0" in here.read("/tmp/wrong"), 3), here.read("/tmp/wrong"))
    print("      " + here.read("/tmp/wrong").splitlines()[0])

try: globals()["part_" + PART]()
except Exception:
    import traceback
    check("%s ran to its end" % PART, False, sys.exc_info()[1]); traceback.print_exc()
finish()

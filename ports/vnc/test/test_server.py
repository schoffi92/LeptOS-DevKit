"""test_server.py - vncd, the LeptOS program itself, in the simulator, with
rfb.py for a viewer and desk for somebody at the screen."""
import os, re, struct, signal, socket, sys, time
from simrun import *
from rfb import Client, Refused

PART = sys.argv[1]
PORT = int(sys.argv[2])
sim = Sim("server-" + PART)
KEYMAPS = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "keymaps.h")).read()

def start(options="", before=""):
    open(sim.root + "/tmp/pw", "w").write("secret99\nwatch123\n")
    sim.run("%s%s & %s < /tmp/pw > /tmp/pw.log; %s > /tmp/vncd.log; echo vncd ended: $? > /tmp/vncd.end; sleep 1000" % (
        before, sim.lept("desk", uid=1000), sim.lept("vncpasswd"), sim.lept("vncd", "-p %d %s" % (PORT, options))))
    ok = wait(lambda: "listening" in sim.read("/tmp/vncd.log") and "ready" in sim.read("/tmp/desk.log"), 15)
    if not check("vncd starts", ok, sim.read("/tmp/vncd.log") + sim.read("/tmp/pw.log")): sim.close(); done()
    time.sleep(0.2)

def keys(ev): return [tuple(int(x, 16) for x in e.split()[1:]) for e in ev if e.startswith("key ")]
def mice(ev): return [tuple(int(x) for x in e.split()[1:]) for e in ev if e.startswith("mouse ")]
def typed(ev): return "".join(chr(k[3]) for k in keys(ev) if k[2] and k[3])
def keysym(ch):
    c = ord(ch)
    return c if c < 0x100 or c == 0x20AC else 0x1000000 | c
SHIFT, CTRL, ALT, ALTGR = 0xFFE1, 0xFFE3, 0xFFE9, 0xFE03

def part_basics():
    # without a password file
    sim.run(sim.lept("vncd", "-p %d" % PORT) + " > /tmp/v.log; echo ended $? >> /tmp/v.log; sleep 100")
    wait(lambda: "ended" in sim.read("/tmp/v.log"), 10)
    check("without a password it does not start", "no password" in sim.read("/tmp/v.log") and "ended 1" in sim.read("/tmp/v.log"), sim.read("/tmp/v.log"))
    sim.close()
    start()
    st = os.stat(sim.root + "/etc/vncd/passwd")
    check("the password file is 0600, in a 0700 folder", st.st_mode & 0o777 == 0o600 and st.st_size == 16 and os.stat(sim.root + "/etc/vncd").st_mode & 0o777 == 0o700)
    a = Client(PORT, "secret99", (Client.RAW, Client.SIZE, Client.CURSOR, Client.QEMU))
    b = Client(PORT, "secret99")
    check("a viewer logs in", (a.w, a.h) == (1024, 768) and a.types == [2] and a.name.startswith("LeptOS"), (a.w, a.h, a.types, a.name))
    check("every challenge is another", a.challenge != b.challenge)
    b.close()
    for bad in ("secret98", "", "watch12"):
        try: Client(PORT, bad); ok = False
        except (Refused, ConnectionError): ok = True
        check("the password %r is refused" % bad, ok)
    # the picture
    a.ask(0)
    check("the picture comes", a.run(5, lambda: a.updates and a.pixel(300, 250) == 0x102030), hex(a.pixel(300, 250)))
    check("the desktop's too", a.pixel(900, 700) == 0x305070, hex(a.pixel(900, 700)))
    check("a pointer's shape comes", a.run(1, lambda: a.cursor) and a.cursor[:2] == (12, 17))
    check("QEMU's key events are offered", a.qemu)
    times = []
    for i in range(20):
        color = 0x400000 + i * 0x0A0B
        t = time.time(); sim.do("fill %06X" % color)
        if not a.run(3, lambda: a.pixel(300, 250) == color and a.pixel(499, 399) == color and a.pixel(100, 100) == color): break
        times.append(time.time() - t)
        a.run(0.05)
    check("20 changes arrive, each within 0.3 s", len(times) == 20 and max(times) < 0.3, times)
    print("      a change is seen after %.0f ms (median; up to 15 of them the desk's)" % (sorted(times)[len(times) // 2] * 1000 if times else 0))
    a.run(0.5)
    n = a.updates; a.run(1.5)
    check("nothing is sent while nothing changes", a.updates == n, a.updates - n)
    before = bytes(a.fb)
    sim.do("rect 37 41 3 2 00FF00")
    a.run(2, lambda: a.pixel(137, 141) == 0xFF00)
    diff = [i for i in range(0, len(before), 4) if before[i:i + 4] != a.fb[i:i + 4]]
    check("a 3x2 change changes just that", len(diff) == 6, len(diff))
    # another size
    sim.events()
    sim.do("mode 800 600")
    a.run(3, lambda: a.sizes)
    if a.sizes:
        a.ask(0)
        check("a new screen size reaches the viewer", a.sizes[-1] == (800, 600) and a.run(3, lambda: a.pixel(700, 500) == 0x305070 or a.pixel(700, 500) != 0), a.sizes)
    else: print("      (the simulator's screen keeps its size: %s)" % sim.events())
    # the end
    a.key(ord("x"), 1); time.sleep(0.3)
    sim.events()
    os.kill(sim.pid("vncd"), signal.SIGTERM)
    check("SIGTERM ends it, with status 0", wait(lambda: "ended: 0" in sim.read("/tmp/vncd.end"), 5), sim.read("/tmp/vncd.end"))
    check("... and no key stays down", (0x2D, 0, 0) in [k[:3] for k in keys(sim.events())])

def part_keys():
    start()
    a = Client(PORT, "secret99", (Client.RAW, Client.QEMU))
    sim.events(0.25)
    names = re.findall(r"keymap_(\w+)\[\]", KEYMAPS)
    maps = KEYMAPS.split("static const")[1:]
    for name, m in zip(names, maps):
        sim.do("layout %s 0" % name); time.sleep(0.8); sim.events(0.25)
        chars, lost = [], []
        for _, lev, dead, ch in re.findall(r"\{(\w+),(\d),(\d),(\w+)\}", m):
            c = chr(int(ch, 16))
            if (c, int(lev)) not in chars: chars.append((c, int(lev)))
        plain = "".join(dict.fromkeys(c for c, _ in chars)) + " "
        for c in plain: a.tap(keysym(c)); time.sleep(0.002)
        got = typed(sim.events(0.25))
        check("%s: all %d characters, as bare keysyms" % (name, len(plain)), got == plain, (got, plain))
        for c, lev in chars:            # as a viewer with the same keyboard sends them
            mods = [s for s, bit in ((SHIFT, 1), (ALTGR, 2)) if lev & bit]
            a.tap(*mods, keysym(c)); time.sleep(0.002)      # LeptOS's mailboxes are short
        want = "".join(c for c, _ in chars)
        got = typed(sim.events(0.25))
        check("%s: ... with their Shift and AltGr" % name, got == want, (got, want))
    sim.do("layout de 0"); time.sleep(0.8); sim.events(0.25)
    a.tap(CTRL, ALT, ord("@")); a.tap(0x1000000 | 0xE9); a.tap(0xFE51); a.tap(ord("a"))
    got = typed(sim.events(0.25))
    check("de: @ as Ctrl+Alt, \u00e9 through the dead key, a dead key itself", got == "@\u00e9\u00e1", got)
    sim.do("layout hu 0"); time.sleep(0.8); sim.events(0.25)
    a.tap(0x1F5); a.tap(0x1FB); a.tap(0x1D5)
    got = typed(sim.events(0.25))
    check("hu: the Latin-2 keysyms", got == "\u0151\u0171\u0150", got)
    sim.do("layout us 0"); time.sleep(0.8); sim.events(0.25)
    special = {0xFF0D: (0x1C, 0), 0xFF08: (0x0E, 0), 0xFF09: (0x0F, 0), 0xFF1B: (1, 0), 0xFFFF: (0x53, 1), 0xFF51: (0x4B, 1),
               0xFF52: (0x48, 1), 0xFF55: (0x49, 1), 0xFFC2: (0x3F, 0), 0xFFC9: (0x58, 0), 0xFFE4: (0x1D, 1), 0xFF95: (0x47, 1)}
    for s in special: a.tap(s)
    got = [k[:3] for k in keys(sim.events(0.25))]
    want = [v + (d,) for v in special.values() for d in (1, 0)]
    check("Enter, arrows, F keys and such", got == want, got)
    a.tap(CTRL, ord("c")); got = [k[:3] for k in keys(sim.events(0.25))]
    check("Ctrl+C", got == [(0x1D, 0, 1), (0x2E, 0, 1), (0x2E, 0, 0), (0x1D, 0, 0)], got)
    a.key(SHIFT, 1); a.key(ord("A"), 1); a.key(SHIFT, 0); a.key(ord("a"), 0); a.tap(ord("b"))
    got = keys(sim.events(0.25))
    check("Shift let go before the letter: no key sticks", typed(["key %X %X %X %X" % k for k in got]) == "Ab" and (0x1E, 0, 0) in [k[:3] for k in got], got)
    a.key(ord("k"), 1)
    for _ in range(10): a.key(ord("k"), 1)
    time.sleep(0.9); a.key(ord("k"), 0); got = [k[:3] for k in keys(sim.events(0.25))]
    check("a held key repeats at LeptOS's rate only", got[-1] == (0x25, 0, 0) and 8 <= len(got) <= 20, len(got))
    a.qkey(0, 0xC8, 1); a.qkey(0, 0xC8, 0); a.qkey(0x1008FF11, 0x1E, 1); a.qkey(0x1008FF11, 0x1E, 0); a.qkey(ord("q"), 0x1E, 1); a.qkey(ord("q"), 0x1E, 0)
    got = [k[:3] for k in keys(sim.events(0.25)) if k[2]]
    check("QEMU's events: the place for an unknown key, the character for a known one", got == [(0x48, 1, 1), (0x1E, 0, 1), (0x10, 0, 1)], got)
    a.tap(0xFFE5); a.tap(ord("a")); got = typed(sim.events(0.25))
    check("Caps Lock is left to the viewer", got == "a", got)
    a.key(ord("w"), 1); a.key(CTRL, 1); time.sleep(0.2); a.close(); time.sleep(0.3)
    got = [k[:3] for k in keys(sim.events(0.25))]
    check("a viewer that vanishes lets its keys go", (0x11, 0, 0) in got and (0x1D, 0, 0) in got, got)
    v = Client(PORT, "watch123"); v.tap(ord("z")); v.pointer(300, 300, 1); v.pointer(300, 300, 0)
    time.sleep(0.2); got = sim.events(0.25)
    check("the watch-only password: no keys, no clicks", not keys(got) and not mice(got), got)
    v.ask(0); check("... but the picture", v.run(3, lambda: v.pixel(300, 250) == 0x102030))
    a = Client(PORT, "secret99"); v.pointer(10, 10, 1); a.pointer(200, 200, 0); a.pointer(210, 210, 0)
    check("a watcher's held button does not block the others", wait(lambda: any(m[1:3] == (210, 210) for m in mice(sim.events(0.25))), 2))

def part_pointer():
    start()
    a = Client(PORT, "secret99"); sim.events()
    bad, n = [], 0
    pts = [(x, 100 + (x * 7) % 300) for x in range(100, 500)] + [(100 + y % 400, y) for y in range(100, 400)]
    for i in range(0, len(pts), 25):
        for p in pts[i:i + 25]: a.pointer(*p); time.sleep(0.003)
        got = [m[1:3] for m in mice(sim.events()) if m[0] == 0]
        n += len(got)
        bad += [p for p in pts[i:i + 25] if p not in got]
    check("the pointer lands on the very pixel, 700 places", not bad, (len(bad), bad[:5], n))
    for b, bit in ((1, 1), (2, 4), (4, 2)):
        a.pointer(250, 250, 0); sim.events(); a.pointer(250, 250, b); a.pointer(250, 250, 0)
        got = [(m[0], m[3]) for m in mice(sim.events()) if m[0] in (1, 2)]
        check("VNC's button %d is LeptOS's %d" % (b, bit), got == [(1, bit), (2, 0)], got)
    a.pointer(250, 250, 16); a.pointer(250, 250, 0); a.pointer(250, 250, 8); a.pointer(250, 250, 0)
    got = [m[4] for m in mice(sim.events()) if m[0] == 3]
    check("the wheel, both ways", got == [1, -1], got)
    wrong = []
    for i in range(300):                # everything at once, as fast as it goes
        x, y = 120 + i, 150 + i // 2
        a.pointer(x, y, 0); a.pointer(x, y, 1); a.pointer(x + 40, y + 30, 1); a.pointer(x + 40, y + 30, 0); a.pointer(x + 7, y + 90, 0)
        got = [m[:3] for m in mice(sim.events()) if m[0] in (1, 2)]
        if got != [(1, x, y), (2, x + 40, y + 30)]: wrong.append((i, got))
    check("300 fast drags start and end where they should", not wrong, (len(wrong), wrong[:3]))
    sim.do("layout us 1"); time.sleep(0.8); sim.events()
    a.pointer(250, 250, 1); a.pointer(250, 250, 0)
    got = [(m[0], m[3]) for m in mice(sim.events()) if m[0] in (1, 2)]
    check("a left-handed session: the viewer's left button is still the left", got == [(1, 1), (2, 0)], got)
    sim.do("layout us 0"); time.sleep(0.8); sim.events()
    a.pointer(300, 300, 1); time.sleep(0.2); a.close(); time.sleep(0.3)
    got = [m[0] for m in mice(sim.events())]
    check("a viewer that vanishes lets the button go", got[-1:] == [2], got)

def part_clipboard():
    start()
    ext = Client(PORT, "secret99", (Client.RAW, Client.EXTCLIP)); old = Client(PORT, "secret99")
    lurker = Client(PORT, login=False); lurker.need(12)
    ext.run(0.8); old.run(0.3); sim.events()
    ext.cut.clear(); old.cut.clear()
    sim.do("clipset \u00e1rv\u00edz \u0151 \u20ac"); 
    ext.run(2, lambda: any(c[0] == "utf8" for c in ext.cut)); old.run(1, lambda: old.cut)
    check("LeptOS's clipboard reaches a viewer, as UTF-8", ("utf8", "\u00e1rv\u00edz \u0151 \u20ac\0".encode()) in ext.cut, ext.cut)
    check("... and as Latin-1 to one without", old.cut == [("latin1", b"\xe1rv\xedz ? ?")], old.cut)
    check("... and not to one that has not logged in", not select_readable(lurker.s))
    ext.cut.clear(); old.cut.clear()
    ext.cut_utf8("t\u0171zfal \u20ac"); time.sleep(0.4); sim.do("clipget"); got = sim.events()
    check("a viewer's text (UTF-8) is on LeptOS's clipboard", "clip 11 t\u0171zfal \u20ac" in got, got)
    old.cut_text(b"caf\xe9"); time.sleep(0.4); sim.do("clipget"); got = sim.events()
    check("... and Latin-1", "clip 5 caf\u00e9" in got, got)
    ext.cut_utf8("\u20ac" * 200); time.sleep(0.4); sim.do("clipget"); got = sim.events()
    check("a long text is cut at 255 bytes, between characters", "clip 255 " + "\u20ac" * 85 in got, got)
    ext.cut.clear(); ext.run(1.5)
    check("what a viewer sent does not come back", not [c for c in ext.cut if c[0] == "utf8"], ext.cut)
    v = Client(PORT, "watch123", (Client.RAW, Client.EXTCLIP)); v.cut_text(b"nope"); time.sleep(0.4); sim.do("clipget"); got = sim.events()
    check("a watcher cannot set it", not any("nope" in g for g in got), got)

def select_readable(s):
    import select
    return bool(select.select([s], [], [], 0.2)[0])

def part_crowd():
    start()
    # nobody gets in by trying
    for i in range(5):
        try: Client(PORT, "wrong%d" % i, source="127.0.0.2")
        except (Refused, ConnectionError): pass
    try: Client(PORT, "secret99", source="127.0.0.2"); ok = False
    except (Refused, ConnectionError, OSError): ok = True
    check("5 wrong passwords: even the right one is refused from there", ok)
    c = Client(PORT, "secret99"); check("... but not from elsewhere", c.w == 1024); c.close()
    slow = Client(PORT, login=False); t0 = time.time(); slow.need(12)
    threads = lambda: len(os.listdir("/proc/%d/task" % sim.pid("vncd")))
    time.sleep(1.5); base = threads()
    for i in range(80):
        c = Client(PORT, "secret99"); c.ask(0); c.message(); c.close()
        if i % 6 == 5: time.sleep(1.1)
    ok = wait(lambda: threads() <= base, 8)
    check("80 viewers come and go: no thread is left behind", ok, (base, threads()))
    many = [Client(PORT, "secret99") for _ in range(8)]
    for m in many: m.ask(0)
    check("8 viewers at once", all(m.run(5, lambda: m.pixel(300, 250) == 0x102030) for m in many))
    time.sleep(0.6)
    try: Client(PORT, "secret99"); ok = False
    except (Refused, ConnectionError, OSError): ok = True
    check("the 9th is refused", ok)
    sim.do("fill 00AA55")
    check("all 8 see a change", all(m.run(5, lambda: m.pixel(300, 250) == 0x00AA55) for m in many))
    for m in many[1:]: m.close()
    time.sleep(0.5)
    # a viewer that reads nothing must not hold up the others
    a = many[0]; stuck = Client(PORT, "secret99"); time.sleep(1.5)
    for _ in range(5): stuck.ask(0)
    a.run(0.5); sim.do("fill 336699")
    check("a viewer that does not read holds up nobody", a.run(2, lambda: a.pixel(300, 250) == 0x336699))
    import random
    rnd = random.Random(1)
    for i in range(40):                 # nonsense after the login, and before it
        try:
            c = Client(PORT, "secret99", source="127.0.0.3") if i % 2 else Client(PORT, login=False, source="127.0.0.4")
            c.send(bytes(rnd.randrange(256) for _ in range(rnd.choice((1, 9, 60, 700))))); time.sleep(0.02); c.close()
        except (OSError, Refused): pass
        if i % 3 == 2: time.sleep(0.4)
    sim.do("fill 112233")
    check("40 connections with nonsense: it still serves", a.run(3, lambda: a.pixel(300, 250) == 0x112233), sim.read("/tmp/vncd.log")[-300:])
    slow.s.settimeout(max(1, t0 + 36 - time.time()))
    try: ok = slow.s.recv(1) == b""
    except socket.timeout: ok = False
    except OSError: ok = True
    check("a connection that does not log in is closed after 30 s", ok and 28 < time.time() - t0 < 36, time.time() - t0)

def part_prompt():
    start(before="(sleep 4; %s) & " % sim.lept("desk", "prompt"))
    a = Client(PORT, "secret99"); a.ask(0); a.run(3, lambda: a.pixel(300, 250) == 0x102030)
    seen = a.run(8, lambda: a.pixel(330, 360) == 0x202838 and a.pixel(690, 408) == 0x202838)
    check("while LeptOS asks for a password, a notice", seen, hex(a.pixel(330, 360)))
    for c in "Pw1": a.tap(ord(c))
    a.tap(0xFF0D)
    check("the prompt can be answered from the viewer", wait(lambda: "prompt 0 Pw1" in sim.read("/tmp/prompt.log"), 5), sim.read("/tmp/prompt.log"))
    check("then the screen is back", a.run(4, lambda: a.pixel(330, 360) == 0x102030), hex(a.pixel(330, 360)))

try: globals()["part_" + PART]()
except Exception as e:
    import traceback; traceback.print_exc()
    check(PART + " ran to its end", False, e)
finally: sim.close()
if failures: print("--- vncd's log\n" + sim.read("/tmp/vncd.log")[-2500:])
done()

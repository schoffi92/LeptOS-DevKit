# SPDX-License-Identifier: GPL-2.0-only
"""test_window.py PART PORT - see run_window_tests.sh."""
import atexit, glob, json, math, os, shutil, signal, struct, sys, time, wave
from simrun import *
from rfb import Client

PART, PORT, SACL = sys.argv[1], int(sys.argv[2]), os.environ["SACL"]
LEFT, RIGHT, UP, DOWN, HOME, DEL, F1 = 0xFF51, 0xFF53, 0xFF52, 0xFF54, 0xFF50, 0xFFFF, 0xFFBE
ENTER, ESC, CTRL, SHIFT, TAB = 0xFF0D, 0xFF1B, 0xFFE3, 0xFFE1, 0xFF09

def tone(path, hz=220, seconds=2, rate=48000):
    w = wave.open(path, "wb")
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
    w.writeframes(b"".join(struct.pack("<h", int(12000 * math.sin(i * math.tau * hz / rate))) for i in range(int(seconds * rate))))
    w.close()

class Window:
    """sacl with a board, seen and used through vncd. (left, top): the row's corner."""
    def __init__(self, board="", prepare=None, screen="1280x800", also=""):
        self.s = s = Sim("sacl-" + PART, screen)
        signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))
        atexit.register(s.close)
        share = s.root + "/apps/sacl/share/sacl/"
        os.makedirs(share + "pedals"); os.makedirs(share + "boards"); os.makedirs(s.root + "/home/jack", exist_ok=True)
        for f in glob.glob(SACL + "/pedals/*/*.saclpedal"): shutil.copy(f, share + "pedals")
        for f in glob.glob(SACL + "/boards/*.saclboard"): shutil.copy(f, share + "boards"); shutil.copy(f, s.root + "/home/jack")
        os.makedirs(s.root + "/apps/sacl/bin"); shutil.copy(BIN + "/sacl-cell", s.root + "/apps/sacl/bin")
        tone(s.root + "/home/jack/a.wav", 110)
        if prepare: prepare(s.root + "/home/jack/")
        open(s.root + "/tmp/asked", "w").close(); os.chmod(s.root + "/tmp/asked", 0o666)
        self.seen = 0
        open(s.root + "/tmp/pw", "w").write("secret99\n\n")
        lept = lambda p, a="", uid=0: s.lept(p, a, uid).replace(DK + "/lib", WORK + "/lib")
        s.run((lept(*also) + " > /tmp/ear.log 2>&1 & " if also else "") + "%s & %s < /tmp/pw > /tmp/pw.log; %s > /tmp/vncd.log 2>&1 & sleep 1.5; %s >> /tmp/sacl.log 2>&1; echo ended $? >> /tmp/sacl.end; sleep 1000" % (
            lept("desk", uid=1000), lept("vncpasswd"), lept("vncd", "-p %d" % PORT), lept("sacl", "--linked " + (board and "/home/jack/" + board), 1000)))
        if not check("the machine runs", wait(lambda: "listening" in s.read("/tmp/vncd.log") and "ready" in s.read("/tmp/desk.log"), 20), s.read("/tmp/vncd.log")): done()
        self.c = c = Client(PORT, "secret99")
        # The row's background is of one colour, nothing else has it.
        def row(): return next((i for i in range(0, len(c.fb), 4 * 7) if bytes(c.fb[i:i + 3]) == b"\x38\x31\x2b"), None)
        begun = time.time(); c.ask(0); wait(lambda: c.run(0.2) or row() is not None, 30); print("  after %.1f s" % (time.time() - begun)); c.run(1.5)
        self.shot("first")
        at = next((i for i in range(0, len(c.fb), 4) if bytes(c.fb[i:i + 3]) == b"\x38\x31\x2b"), None)
        if not check("the window is there", at is not None, s.read("/tmp/sacl.log") + s.read("/tmp/sacl.end")): done()
        self.left, self.top = at // 4 % c.w, at // 4 // c.w
    def shot(self, name):
        c = self.c
        with open(os.path.join(WORK, "%s-%s.ppm" % (PART, name)), "wb") as f:
            f.write(b"P6 %d %d 255\n" % (c.w, c.h) + b"".join(bytes((c.fb[i + 2], c.fb[i + 1], c.fb[i])) for i in range(0, len(c.fb), 4)))
    def keys(self, *syms, wait=0.4): self.c.tap(*syms); self.c.run(wait)
    def type(self, s, wait=0.4):
        for ch in s: self.c.tap(ord(ch)); time.sleep(0.004)
        self.c.run(wait)
    def click(self, x, y, b=1, times=1, wait=0.4):          # in the row
        x += self.left; y += self.top
        self.c.pointer(x, y); self.c.run(0.03)
        for _ in range(times): self.c.pointer(x, y, b); self.c.run(0.03); self.c.pointer(x, y); self.c.run(0.03)
        self.c.run(wait)
    def drag(self, x, y, dx, dy):
        x += self.left; y += self.top
        self.c.pointer(x, y); self.c.pointer(x, y, 1); self.c.run(0.05)
        for i in range(1, 9): self.c.pointer(x + dx * i // 8, y + dy * i // 8, 1); self.c.run(0.03)
        self.c.pointer(x + dx, y + dy); self.c.run(0.4)
    def until(self, f, seconds=4): self.c.run(seconds, f); return f()
    def rgb(self, x, y):
        v = self.c.pixel(x + self.left, y + self.top)
        return "%06x" % (v & 0xFFFFFF)
    def save(self, name):
        """The board, through File, Save (as)."""
        self.keys(CTRL, ord("s"), wait=0.8)
        path = self.s.root + "/home/jack/" + name
        try: return {p["id"]: p for p in json.load(open(path))["pedals"]}, [p["id"] for p in json.load(open(path))["pedals"]]
        except (OSError, ValueError) as e: check("saved", 0, e); self.shot("unsaved"); done()
    def answer(self, *lines):
        """What the next dialogs are to be told (test/dialogs.c)."""
        path = self.s.root + "/tmp/answers"
        open(path, "w").write("".join(l + "\n" for l in lines)); os.chmod(path, 0o666)
        self.seen = len(self.s.read("/tmp/asked"))
    def asked(self): return self.s.read("/tmp/asked")[self.seen:]
    def alive(self): return not self.s.read("/tmp/sacl.end")

def json_of(pedal): return json.load(open(glob.glob(SACL + "/pedals/%s/pedal.json" % pedal)[0]))

def place(w, board, id, what, dy=0):
    """Where a control is: by the pedal's own file."""
    x = 46
    for p in json.load(open(SACL + "/boards/%s.saclboard" % board))["pedals"]:
        j = next(j for j in map(lambda f: json.load(open(f)), glob.glob(SACL + "/pedals/*/pedal.json")) if j["id"] == p["pedal"])
        if p["id"] == id:
            if what is None: return x, 44, j
            c = next(c for c in j["controls"] if what in (c.get("sets"), c.get("value")))
            return x + c["at"][0], 44 + c["at"][1] + dy
        x += j["size"][0] + 26

def part_look():
    w = Window("guitar.saclboard"); w.shot("guitar")
    x, y, j = place(w, "guitar", "tuner", None)
    check("the tuner is on: green", w.rgb(x + 8, 22) == "3fc66b", w.rgb(x + 8, 22))
    x, y, j = place(w, "guitar", "octave", None)
    check("the octave shifter is off: grey, and dark", w.rgb(x + 32, 22) == "5a5f66", w.rgb(x + 32, 22))
    w.click(x + 20, 22)
    check("a click on its switch: on", w.rgb(x + 8, 22) == "3fc66b", w.rgb(x + 8, 22)); w.shot("on")
    b, order = w.save("guitar.saclboard")
    check("saved: it is on, the rest as before", b["octave"]["on"] and order == ["tuner", "boost", "octave", "eq", "looper", "forward"], (order, b["octave"]))
    w.keys(CTRL, ord("q"), wait=1.5)
    check("Ctrl+Q ends it, nothing asked", "ended 0" in w.s.read("/tmp/sacl.end"), w.s.read("/tmp/sacl.end") + w.s.read("/tmp/sacl.log"))
    done()

def part_turn():
    w = Window("guitar.saclboard")
    x, y = place(w, "guitar", "boost", "boost.gain", -6)
    get = lambda: w.save("guitar.saclboard")[0]["boost"].get("settings", {}).get("boost.gain", 0)
    a = get()
    w.drag(x, y, 0, -40); b = get(); w.shot("up")
    check("a knob dragged up", b > a, (a, b))
    w.drag(x, y, 0, 300); c = get()
    check("and far down: its least", c == -20 or c < a, c)
    w.click(x, y, 8, 3); d = get()
    check("the wheel up", d > c, (c, d))
    w.click(x, y, times=2); e = get()
    check("a double click: as at first", e == 0, e)
    x, y = place(w, "guitar", "tuner", "tuner.mute")
    w.click(x, y)
    check("a switch: the next choice, in its colour", w.rgb(x - 30, y) == "5a5f66" and w.save("guitar.saclboard")[0]["tuner"]["settings"]["tuner.mute"] == "Muted", w.rgb(x - 30, y))
    w.drag(place(w, "guitar", "boost", None)[0] + 30, 60, -300, 0)
    order = w.save("guitar.saclboard")[1]; w.shot("moved")
    check("a pedal dragged before the tuner", order[:2] == ["boost", "tuner"], order)
    w.keys(CTRL, RIGHT); order = w.save("guitar.saclboard")[1]
    check("Ctrl+Right: back again", order[:2] == ["tuner", "boost"], order)
    done()

def part_boards():
    w = Window(); w.shot("empty")
    w.keys(CTRL, ord("e"), wait=1); w.shot("add")
    w.keys(ENTER, wait=1); w.shot("added")
    check("Ctrl+E, Enter: a pedal is there", w.rgb(46 + 8, 22) == "3fc66b", w.rgb(54, 22))
    w.answer("-"); w.keys(CTRL, ord("s"), wait=1)
    check("Save asks for a file; cancelled, nothing is written", ".saclboard" in w.asked() and not glob.glob(w.s.root + "/home/jack/mine*"), w.asked())
    w.answer("/home/jack/mine"); w.keys(CTRL, ord("s"), wait=1)
    try: b = json.load(open(w.s.root + "/home/jack/mine.saclboard"))
    except OSError as e: b = {"name": e, "pedals": []}
    check("saved with its ending, and called so", len(b["pedals"]) == 1 and b["name"] == "mine", b)
    w.click(60, 60); w.keys(DEL)
    check("Delete: gone", w.save("mine.saclboard")[1] == [], "")
    w.keys(CTRL, ord("e"), wait=1); w.keys(ENTER, wait=1)
    w.answer("-"); w.keys(CTRL, ord("n"), wait=1)
    check("Ctrl+N asks about the changes; No: they stay", "not saved" in w.asked() and w.rgb(54, 22) == "3fc66b", w.asked())
    w.answer("-"); w.keys(CTRL, ord("q"), wait=1); check("so does Ctrl+Q", "not saved" in w.asked() and w.alive(), w.asked())
    w.answer("ok", "/home/jack/voice.saclboard"); w.keys(CTRL, ord("o"), wait=1.5); w.shot("voice")
    check("another is opened", w.save("voice.saclboard")[1] == [p["id"] for p in json.load(open(SACL + "/boards/voice.saclboard"))["pedals"]], "")
    open(w.s.root + "/home/jack/bad.saclboard", "w").write("{no")
    w.answer("/home/jack/bad.saclboard"); w.keys(CTRL, ord("o"), wait=1)
    check("a damaged one is refused, with words", "cannot be opened" in w.asked() and w.alive(), w.asked())
    done()

def part_install():
    w = Window()
    shutil.copy(SACL + "/pedals/tuner/tuner.saclpedal", w.s.root + "/home/jack/new.saclpedal")
    open(w.s.root + "/home/jack/not.saclpedal", "w").write("PK nonsense")
    def menu(): w.click(20, -44, wait=0.5); w.type("i", wait=1)
    w.answer("/home/jack/not.saclpedal"); menu()
    check("what is no pedal is not installed", "not.saclpedal" in w.asked(), w.asked())
    w.answer("/home/jack/new.saclpedal", "-"); menu()
    own = w.s.root + "/home/jack/.local/share/sacl/pedals/"
    check("a pedal: it says what that means; No", "is a program" in w.asked() and not os.listdir(own), w.asked())
    w.answer("/home/jack/new.saclpedal", "ok"); menu()
    check("Yes: it is there", os.listdir(own) == ["tuner.saclpedal"], os.listdir(own))
    done()

def part_sound():
    w = Window("guitar.saclboard")
    w.answer("/home/jack/a.wav"); w.keys(CTRL, ord("f"), wait=1)
    check("Ctrl+F asks for a .wav", "|.wav|" in w.asked(), w.asked())
    w.keys(CTRL, ord("p"), wait=1.5); w.shot("plays")
    x, y = place(w, "guitar", "tuner", "tuner.intune")
    check("the tuner hears the A in the file", w.until(lambda: w.rgb(x, y) == "3fc66b"), w.rgb(x, y))
    x, y = place(w, "guitar", "tuner", "tuner.mute"); w.click(x, y); w.c.run(0.5)
    check("changed while it plays", w.rgb(x - 30, y) == "5a5f66", "")
    w.keys(CTRL, ord("p"), wait=1); w.shot("stopped"); w.keys(CTRL, ord("p"), wait=1); w.keys(CTRL, ord("n"), wait=1)
    check("stopped, played again, the board changed meanwhile", w.alive(), w.s.read("/tmp/sacl.log"))
    done()

def part_output():
    w = Window("own.saclboard", lambda home: board(home, "O", "cleanboost"))
    conf = w.s.root + "/home/jack/.config/sacl/output.json"
    w.keys(CTRL, ord("u"), wait=1); w.shot("dialog")
    w.keys(ESC, wait=0.6); check("looked at, not changed: no file", not os.path.exists(conf))
    w.keys(CTRL, ord("u"), wait=1); w.keys(LEFT); w.keys(LEFT); w.keys(ESC, wait=0.6); check("cancelled: no file", not os.path.exists(conf))
    w.keys(CTRL, ord("u"), wait=1); w.keys(LEFT); w.keys(LEFT); w.keys(TAB); w.keys(ord(" ")); w.shot("off"); w.keys(ENTER, wait=0.8); w.shot("unprotected")
    try: got = json.load(open(conf))
    except (OSError, ValueError) as e: got = str(e)
    check("the volume down, the protection off: saved", got == {"format": 1, "volume": -2, "protect": False, "highest": -1, "average": -6, "low_cut": 20}, got)
    w.keys(CTRL, ord("u"), wait=1); w.keys(TAB); w.keys(ord(" ")); w.keys(ENTER, wait=0.8)
    check("and on again", json.load(open(conf))["protect"] is True)
    w.answer("/home/jack/a.wav"); w.keys(CTRL, ord("f"), wait=1); w.keys(CTRL, ord("p"), wait=1); w.shot("plays"); check("it plays", w.alive())
    done()

def part_card():
    """SACL as a sound card, with LeptOS's audiod: what goes where, and how loud (ear.c)."""
    w = Window("own.saclboard", lambda home: board(home, "Card", "cleanboost", "forward"), also=("ear", "/tmp/ear Programs SACL Guitar sim"))
    def now():
        links, loud = set(), {}
        for l in w.s.read("/tmp/ear").splitlines():
            k, a, b = l.split(" ")
            if k == "link": links.add((a, b))
            else: loud[a] = float(b)
        return links, loud
    near = lambda name, v: abs(now()[1].get(name, -1) - v) < 0.02 * max(v, 0.1)
    both = lambda a, b: {("%s:%d" % (a, i), "%s:%d" % (b, i)) for i in (0, 1)}
    direct = both("Programs", "sim")
    def see(what, f): check(what, w.until(f, 8), now())
    see("before: what programs play goes straight to the card", lambda: now()[0] == direct and near("Programs:0", 0.1))
    x = 46; j = json_of("boost"); k = next(c for c in j["controls"] if c.get("sets") == "boost.gain")
    def dialog(*keys):
        w.keys(CTRL, ord("d"), wait=0.8)
        for k in keys: w.keys(k, wait=0.25)
        w.shot("dialog%d" % len(keys)); w.keys(ENTER, wait=1)
    dialog(ord(" "))
    see("a sound card: what programs play goes through it, and no longer past it", lambda: now()[0] == both("Programs", "SACL") | both("SACL", "sim"))
    see("the same sound comes out, by the pedals and raw", lambda: all(near("SACL:%d" % i, 0.1) for i in range(4)) and near("sim:0", 0.1))
    w.drag(x + k["at"][0], 44 + k["at"][1] - 6, 0, -60); w.shot("louder")
    see("a pedal turned up is heard, the raw sound is as before", lambda: now()[1].get("SACL:0", 0) > 0.3 and near("SACL:2", 0.1) and now()[1].get("sim:1", 0) > 0.3)
    w.click(x + k["at"][0], 44 + k["at"][1] - 6, times=2)
    x2 = x + j["size"][0] + 26; f = json_of("forward")
    at = lambda what: next((x2 + c["at"][0], 44 + c["at"][1]) for c in f["controls"] if c.get("sets") == "forward." + what)
    w.answer("Guitar"); w.click(*at("name"), wait=1); w.click(*at("forward"), wait=1); w.shot("forward")
    see("Forward is a node of its own, not a program: no circle", lambda: now()[0] == both("Programs", "SACL") | both("SACL", "sim") | both("Guitar", "sim") and near("Guitar:0", 0.1) and near("Programs:0", 0.1) and near("SACL:0", 0))
    w.click(*at("forward"), wait=1)
    see("Forward off: its node is silent, and stays for who is linked to it", lambda: now()[0] == both("Programs", "SACL") | both("SACL", "sim") | both("Guitar", "sim") and near("SACL:0", 0.1) and near("Guitar:0", 0))
    w.click(*at("forward"), wait=1); dialog(ord(" "))
    see("no card any more, while Forward plays: programs are heard as before", lambda: now()[0] == direct and near("SACL:0", -1))
    w.click(*at("forward"), wait=1)
    dialog(ord(" "), TAB, DOWN, DOWN, TAB, ord(" "))
    see("only what is linked to it: no links", lambda: now()[0] - both("Guitar", "sim") == direct and near("SACL:0", 0))
    w.answer("/home/jack/a.wav"); w.keys(CTRL, ord("f"), wait=1); w.keys(CTRL, ord("p"), wait=0.6)
    see("a sound file plays through the card", lambda: near("SACL:0", 12000 / 32768) and near("SACL:2", 0))
    dialog(TAB, UP, TAB)
    check("no microphone here: said", "microphone" in w.asked(), w.asked()); w.shot("nomic")
    dialog(ord(" "), TAB, HOME, TAB, ord(" ")); see("programs again", lambda: ("SACL:0", "sim:0") in now()[0])
    w.answer("ok"); w.keys(CTRL, ord("q"), wait=1.5)
    see("SACL ends: all as at first", lambda: now()[0] == direct and not w.alive())
    done()

def part_midi():
    """A MIDI device's knobs and keys (keys.c), linked in the window."""
    def prepare(home):
        board(home, "M", "cleanboost", "looper4")
        tmp = os.path.dirname(os.path.dirname(os.path.dirname(home))) + "/tmp/midi"
        open(tmp, "wb").close(); os.chmod(tmp, 0o666)
    w = Window("own.saclboard", prepare, also=("keys", ""))
    path = w.s.root + "/tmp/midi"
    def play(*messages, wait=0.6):
        with open(path, "ab") as f: f.write(b"".join(bytes((m[0] >> 4, *m)).ljust(4, b"\0") for m in messages))
        w.c.run(wait)
    x = 46; j = json_of("boost"); k = next(c for c in j["controls"] if c.get("sets") == "boost.gain")
    x2 = x + j["size"][0] + 26; slot = next(c for c in json_of("looper")["controls"] if c.get("sets") == "looper.slot1")
    knob = (x + k["at"][0], 44 + k["at"][1] - 6)
    links = lambda: json.load(open(w.s.root + "/home/jack/own.saclboard")).get("midi", [])
    dialog = lambda: w.keys(CTRL, ord("m"), wait=0.9)
    w.click(*knob); dialog(); w.shot("dialog")
    play((0xB2, 74, 5), (0xB2, 74, 9)); w.shot("linked")
    w.keys(ENTER, wait=0.5); pedals, _ = w.save("own.saclboard")
    gain = lambda: pedals["cleanboost"]["settings"].get("boost.gain", 0)
    check("a knob is linked by turning the device's", links() == [{"control": 74, "channel": 3, "pedal": "cleanboost", "set": "boost.gain"}], links())
    before = [w.rgb(knob[0] + dx, knob[1] + dy) for dx in range(-14, 15, 2) for dy in range(-14, 15, 2)]
    play(*[(0xB2, 74, v) for v in range(10, 128)]); w.shot("turned"); pedals, _ = w.save("own.saclboard")
    check("and turned by it", gain() == 20, gain())
    check("on the screen too", before != [w.rgb(knob[0] + dx, knob[1] + dy) for dx in range(-14, 15, 2) for dy in range(-14, 15, 2)])
    w.click(x + 60, 60); dialog(); play((0x90, 48, 100), (0x80, 48, 0)); w.shot("switch"); w.keys(ENTER, wait=0.5)
    play((0x90, 48, 100), (0x80, 48, 0)); pedals, _ = w.save("own.saclboard")
    check("a key for the pedal itself", {"note": 48, "channel": 1, "pedal": "cleanboost"} in links() and pedals["cleanboost"]["on"] is False, (links(), pedals["cleanboost"]["on"]))
    w.click(x2 + slot["at"][0], 44 + slot["at"][1], wait=0.6); w.keys(ESC, wait=0.4)
    dialog(); play((0x90, 50, 100)); w.shot("slot"); w.keys(TAB, wait=0.2); w.keys(ord(" "), wait=0.5); w.keys(ENTER, wait=0.5); w.save("own.saclboard")
    check("a recording switch goes Recording, Active, Inactive; on any channel", {"note": 50, "pedal": "looper4", "set": "looper.slot1", "step": -1} in links(), links())
    w.click(*knob); w.click(*knob, times=2); dialog(); w.keys(TAB, wait=0.2); w.keys(TAB, wait=0.2); w.shot("remove"); w.keys(ord(" "), wait=0.4); w.shot("removed"); w.keys(ESC, wait=0.5); w.save("own.saclboard")
    check("a link is removed", len(links()) == 2 and not any(l.get("control") for l in links()), links())
    os.remove(path); w.c.run(1.5); dialog(); w.shot("none"); w.keys(ESC, wait=0.4)
    w.keys(CTRL, ord("q"), wait=1.5)
    check("SACL ends", w.until(lambda: not w.alive()))
    done()

def part_forward():
    w = Window("own.saclboard", lambda home: board(home, "F", "forward"))
    j = json_of("forward")
    at = lambda what: next((46 + c["at"][0], 44 + c["at"][1]) for c in j["controls"] if c.get("sets") == "forward." + what)
    w.answer("take"); w.click(*at("file"), wait=1); w.shot("named")
    check("the entry asks for its words", "inputbox" in w.asked(), w.asked())
    to = at("to"); w.click(*to); w.shot("menu"); w.keys(DOWN); w.keys(DOWN); w.keys(ENTER)
    w.keys(CTRL, ord("p"), wait=0.6); w.click(*at("forward"), wait=1); w.click(*at("forward"), wait=1); w.shot("written")
    check("a file named without a folder is in the home folder", os.path.exists(w.s.root + "/home/jack/take.wav"), os.listdir(w.s.root + "/home/jack"))
    done()

def part_cables():
    w = Window("two-ways.saclboard"); w.shot("cables")
    colours = {w.rgb(x, y) for x in range(0, 960, 3) for y in range(330, 520, 2)}
    check("cables under the pedals", colours & {"e0a030", "5fb0e8", "7cc86a"}, "")
    get = lambda: w.save("two-ways.saclboard")[0]["octave"].get("in")
    w.click(450, 60); a = get(); w.keys(CTRL, ord("k"), wait=1); w.keys(ESC); b = get()
    check("Cables, Esc: as they were", a == b, (a, b))
    w.keys(CTRL, ord("k"), wait=1); w.keys(UP); w.keys(UP); w.shot("dialog"); w.keys(ENTER, wait=1); w.shot("changed"); c = get()
    check("the octave shifter hears the board's input", c == ["input"], c)
    done()

def part_keys():
    w = Window("guitar.saclboard")
    get = lambda: w.save("guitar.saclboard")[0]["tuner"].get("settings", {}).get("tuner.reference", 440)
    w.keys(RIGHT); w.keys(UP); w.shot("first-knob"); a = get()
    w.keys(UP); b = get()
    check("Right, then Up: the first knob turns", b > a > 439, (a, b))
    w.keys(HOME); check("Home: as at first", get() == 440, get())
    for _ in range(12): w.keys(RIGHT, wait=0.1)
    w.c.run(0.4); w.shot("far")
    check("the row follows", w.rgb(46 + 340, 100) != "35344b", w.rgb(46 + 340, 100))
    w.keys(F1, wait=1); check("F1 tells about the pedal", "GPL" in w.asked(), w.asked())
    done()

def board(home, name, *pedals):
    json.dump({"format": 1, "kind": "board", "name": name, "pedals": [{"id": p, "pedal": p, "version": "1.0", "on": True, "settings": {}} for p in pedals]}, open(home + "own.saclboard", "w"))

def cells(w):
    """The processes of this window's pedals: the ids of their effects."""
    out = []
    for p in os.listdir("/proc"):
        try: c = open("/proc/%s/cmdline" % p, "rb").read().split(b"\0"); mine = os.getsid(int(p)) == w.s.p.pid
        except (OSError, ValueError): continue
        if mine and b"sacl-cell" in c: out.append((c[c.index(b"sacl-cell") + 2].decode(), int(p)))
    return sorted(out)

def part_crash():
    w = Window("own.saclboard", lambda home: board(home, "Crash", "trouble", "looper4"))
    check("each pedal has a process", [c[0] for c in cells(w)] == ["looper", "trouble"], cells(w))
    w.answer("/home/jack/a.wav"); w.click(46 + 460 + 26 + 61, 44 + 276, wait=1)
    x, y = 46 + 460 + 26 + 88, 44 + 150
    w.click(x, y); w.click(x, y + 18 + 4 + 30, wait=0.5)
    w.keys(CTRL, ord("p"), wait=0.8)
    going = lambda: w.rgb(46 + 460 + 26 + 60, 44 + 46)
    button = lambda what: next((46 + c["at"][0], 44 + c["at"][1]) for c in json_of("trouble")["controls"] if c.get("sets") == "trouble." + what)
    for what in ("crash", "stuck"):
        w.click(*button(what), wait=1.2); w.shot(what)
        check(what + ": it is muted, and says so", w.rgb(46 + 14, 44 + 80) == "c0282e", w.rgb(46 + 14, 44 + 80))
        check("its process is gone or gets no more time, the looper's is there", "looper" in [c[0] for c in cells(w)] and w.alive(), cells(w))
        n = [bytes(w.c.fb)]; w.c.run(0.5); n.append(bytes(w.c.fb))
        check("the loop goes on", n[0] != n[1] and w.rgb(x - 38, y) == "3fc66b", "")
        w.click(46 + 60, 44 + 60, wait=1)
        check("a click: it is back", w.rgb(46 + 14, 44 + 80) != "c0282e" and [c[0] for c in cells(w)] == ["looper", "trouble"], cells(w)); w.shot(what + "-back")
    w.keys(CTRL, ord("q"), wait=1.5)
    check("the window ends, and leaves no process", not w.alive() and not cells(w), cells(w))
    done()

def part_killed():
    w = Window("own.saclboard", lambda home: board(home, "K", "tuner", "delay"))
    main = [int(p) for p in os.listdir("/proc") if p.isdigit() and os.path.exists("/proc/%s/cmdline" % p) and b"--linked" in open("/proc/%s/cmdline" % p, "rb").read() and os.getsid(int(p)) == w.s.p.pid]
    main = [p for p in main if open("/proc/%d/cmdline" % p, "rb").read().split(b"\0")[0].endswith(b"leptrun")]
    check("its process, and two of its pedals", len(main) == 1 and len(cells(w)) == 2, (main, cells(w)))
    for p in main: os.kill(p, signal.SIGKILL)
    check("the window is killed: its pedals' processes end by themselves", wait(lambda: not cells(w), 5) or not cells(w), cells(w))
    done()

def part_looper():
    w = Window("own.saclboard", lambda home: board(home, "Loop", "looper4")); w.shot("looper")
    w.answer("/home/jack/a.wav"); w.keys(CTRL, ord("f"), wait=1); w.keys(CTRL, ord("p"), wait=0.6)
    x, y = 46 + 88, 44 + 150
    def slot(choice, wait=0.4):         # from its menu: 1 Inactive, 2 Active, 3 Recording
        w.click(x, y)
        if choice == 3: w.shot("menu")
        w.click(x, y + 18 + 4 + 20 * choice - 10, wait=wait)
    slot(3, 1.2); w.shot("records")
    check("the slot records: red", w.rgb(x - 38, y) == "e5484d", w.rgb(x - 38, y))
    slot(2, 0.6); w.shot("recorded")
    check("its menu, Active: green", w.rgb(x - 38, y) == "3fc66b", w.rgb(x - 38, y))
    check("its light says that it holds something", w.rgb(x, 44 + 96) == "ffd34d", w.rgb(x, 44 + 96))
    w.answer("-"); w.keys(CTRL, ord("q"), wait=1)
    check("it does not end without a word about the loop", "recordings" in w.asked() and w.alive(), w.asked())
    w.answer("/home/jack/loop"); w.click(46 + 115, 44 + 276, wait=1)
    def frames():
        try: return wave.open(w.s.root + "/home/jack/loop.wav").getnframes()
        except (OSError, EOFError): return 0
    check("Save writes it", w.until(lambda: 24000 < frames() < 200000, 10), frames())
    w.answer("/home/jack/loop.wav"); w.click(46 + 189, 44 + 276, wait=1)
    check("Load, into the second slot", w.until(lambda: w.rgb(46 + 216, 44 + 96) == "ffd34d", 10), w.rgb(46 + 216, 44 + 96)); w.shot("loaded")
    slot(1)
    w.answer("ok"); w.keys(CTRL, ord("q"), wait=1.5)
    check("saved: nothing more about recordings", "recordings" not in w.asked() and not w.alive(), w.asked())
    done()

def part_broken():
    w = Window("own.saclboard", lambda home: board(home, "Bad", "nobody", "trouble")); w.shot("missing")
    c = next(c for c in json_of("trouble")["controls"] if str(c.get("sets", "")).endswith(".invalid"))
    x = 46 + 220 + 26
    check("a pedal nobody has: grey, with the other beside it", w.rgb(60, 150) == "4a525a" and w.rgb(x + 8, 22) == "3fc66b", (w.rgb(60, 150), w.rgb(x + 8, 22)))
    w.keys(CTRL, ord("p"), wait=0.6)
    w.click(x + c["at"][0], 44 + c["at"][1], wait=1); w.shot("muted")
    check("a pedal that sends nonsense is muted, and says so", w.rgb(x + 14, 44 + 80) == "c0282e", w.rgb(x + 14, 44 + 80))
    w.click(x + 60, 44 + 60, wait=0.6)
    check("a click there: it is still broken, so muted again", w.rgb(x + 14, 44 + 80) == "c0282e", "")
    c = next(c for c in json_of("trouble")["controls"] if c.get("label") == "Behave")
    w.click(x + c["at"][0], 44 + c["at"][1]); w.click(x + 60, 44 + 60, wait=0.6); w.shot("again")
    check("made to behave, and clicked: it goes on", w.rgb(x + 14, 44 + 80) != "c0282e", "")
    done()

{k[5:]: v for k, v in list(globals().items()) if k.startswith("part_")}[PART]()

"""simrun.py - the simulated LeptOS with the tests' programs in it, and
PASS/FAIL lines. The shell scripts here set DK, WORK and BIN."""
import shutil, os, re, signal, subprocess, sys, time

DK, WORK, BIN = os.environ["DK"], os.environ["WORK"], os.environ["BIN"]
failures = 0

def check(name, ok, more=""):
    global failures
    if not ok: failures += 1
    print("%s: %s%s" % ("PASS" if ok else "FAIL", name, "" if ok or more == "" else "   (%s)" % (more,)), flush=True)
    return ok

def wait(f, seconds=5):
    end = time.time() + seconds
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(0.01)
    return f()

class Sim:
    """One simulated machine, with its own disk (a copy of WORK/sim)."""
    def __init__(self, name, screen="1024x768"):
        self.dir = os.path.join(WORK, "sim-" + name)
        subprocess.run(["rm", "-rf", self.dir], check=True)
        subprocess.run(["cp", "-a", os.path.join(WORK, "sim"), self.dir], check=True)
        self.root = self.dir + "/root"
        shutil.copy(DK + "/sim/linux/bin/clipd", self.root + "/bin/clipd"); os.chmod(self.root + "/bin/clipd", 0o755)
        self.log = open(os.path.join(WORK, name + ".log"), "w")
        self.screen = screen
        self.p = None
        self.at = 0
        self.cmd = open(self.root + "/tmp/desk.cmd", "w")
        os.chmod(self.root + "/tmp/desk.cmd", 0o644)
    def run(self, script):
        env = dict(os.environ, LEPTOS_SIM_STATE=self.dir)
        # The clipboard is the session's user's: root's here, so jack gets
        # one of his own, as the greeter starts it on LeptOS.
        script = "for p in $(ps | grep clipd | sed 's/^ *//' | cut -d' ' -f1); do kill $p; done; clipd 1000 1000 & sleep 0.3; " + script
        self.p = subprocess.Popen([DK + "/bin/leptos-sim", "--screen", self.screen, "--", "sh", "-c", script],
                                  env=env, stdout=self.log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                  start_new_session=True)
    def lept(self, prog, args="", uid=0):
        return "/bin/leptrun %s%s/lib %s/%s %s" % ("-u %d " % uid if uid else "", DK, BIN, prog, args)
    def read(self, path):
        try: return open(self.root + path, encoding="utf-8", errors="replace").read()
        except FileNotFoundError: return ""
    # the desk: commands and its log
    def do(self, line):
        self.cmd.write(line + "\n"); self.cmd.flush()
    def new(self):
        t = self.read("/tmp/desk.log")
        end = t.rfind("\n") + 1
        out, self.at = t[self.at:end], end
        return out.splitlines()
    n = 0
    def events(self, quiet=0.06, seconds=8):
        """What the desk has logged since the last call, up to now: until
        nothing more has come for a while (vncd feeds keys one by one)."""
        got, end, last = [], time.time() + seconds, time.time()
        while time.time() < min(last + quiet, end):
            new = self.new()
            if new: got += new; last = time.time()
            time.sleep(0.01)
        Sim.n += 1
        mark = "mark %d" % Sim.n
        self.do(mark)
        def seen():
            got.extend(self.new())
            return mark in got
        if not wait(seen, 5): raise RuntimeError("the desk does not answer")
        return got[:got.index(mark)]
    def pid(self, prog):
        for p in os.listdir("/proc"):
            if not p.isdigit(): continue
            try: c = open("/proc/%s/cmdline" % p, "rb").read().split(b"\0")
            except OSError: continue
            name = prog.encode()                    # (a child's: leptrun -x file lib name ...)
            if c[0] in (b"/bin/leptrun", b"leptrun") and any(a == name or a.endswith(b"/" + name) for a in c[1:8]):
                try: sid = os.getsid(int(p))
                except OSError: continue
                if sid == self.p.pid: return int(p)
        return 0
    def close(self):
        if self.p and self.p.poll() is None:
            os.killpg(self.p.pid, signal.SIGTERM)
            try: self.p.wait(3)
            except subprocess.TimeoutExpired: os.killpg(self.p.pid, signal.SIGKILL); self.p.wait()
        try: os.killpg(self.p.pid, signal.SIGKILL)
        except (OSError, AttributeError): pass

def done():
    print("%s" % ("all passed" if not failures else "%d FAILED" % failures))
    sys.exit(1 if failures else 0)

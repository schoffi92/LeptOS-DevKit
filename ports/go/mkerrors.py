#!/usr/bin/env python3
# mkerrors.py - make syscall's (or x/sys/unix's) zerrors file for LeptOS:
# the constants, errors and signals of LeptOS's headers, as Go's
# mkerrors.sh makes them on other systems.
#
#   mkerrors.py PACKAGE GO CFLAGS... > zerrors_leptos_amd64.go
#
# The C preprocessor lists the macros; cgo -godefs works their values out
# (so expressions and casts are fine); the errno strings are the comments
# in newlib's <sys/errno.h>, the signal strings Go's usual ones.
import os, re, subprocess, sys, tempfile

pkg, gotool, cflags = sys.argv[1], sys.argv[2], sys.argv[3:]

INCLUDES = """
#include <sys/types.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <dirent.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
"""

# The names that become constants (mkerrors.sh's list, for what LeptOS has).
PATTERN = re.compile(r"^(" + "|".join([
    r"AF_\w+", r"PF_\w+", r"SOCK_\w+", r"SOL_\w+", r"SO_\w+", r"SOMAXCONN",
    r"IPPROTO_\w+", r"IP_\w+", r"IPV6_\w+", r"TCP_\w+", r"MSG_\w+", r"SHUT_\w+",
    r"INADDR_\w+",
    r"O_\w+", r"F_\w+", r"FD_CLOEXEC", r"AT_\w+", r"LOCK_\w+",
    r"PROT_\w+", r"MAP_\w+", r"MS_\w+",
    r"W(NOHANG|UNTRACED|CONTINUED|EXITED|STOPPED|NOWAIT)",
    r"POLL\w+", r"RLIMIT_\w+", r"RUSAGE_\w+", r"DT_\w+",
    r"TIOC\w+", r"TC\w+", r"B[0-9]+", r"[IOCL]FLAG\w*", r"CS[5-8]", r"CSIZE",
    r"CSTOPB", r"CREAD", r"PAR\w+", r"HUPCL", r"CLOCAL", r"CRTSCTS",
    r"IGN\w+", r"BRKINT", r"INPCK", r"ISTRIP", r"INLCR", r"ICRNL", r"IXON",
    r"IXOFF", r"IXANY", r"IMAXBEL", r"IUTF8", r"OPOST", r"ONLCR", r"OCRNL",
    r"ONOCR", r"ONLRET", r"ISIG", r"ICANON", r"ECHO\w*", r"NOFLSH", r"TOSTOP",
    r"IEXTEN", r"V[A-Z]+[0-9]*", r"NCCS",
    r"ELF\w+",
]) + r")$")

EXCLUDE = re.compile(r"^(SIG_\w+|O_ACCMODE_\w+|.*_H|F_OK_\w+|IP_HDRINCL_\w+|ELFMAG\w*|ELF_\w+)$")


def run(args, **kw):
    return subprocess.run(args, check=True, capture_output=True, text=True, **kw).stdout


with tempfile.TemporaryDirectory() as tmp:
    h = os.path.join(tmp, "all.h")
    open(h, "w").write(INCLUDES)
    macros = run(["gcc", "-E", "-dM"] + cflags + [h])
    # errno and signal names: those <errno.h> and <signal.h> define.
    def defined_in(header):
        hh = os.path.join(tmp, "one.h")
        open(hh, "w").write("#include <%s>\n" % header)
        return set(re.findall(r"#define (\w+)", run(["gcc", "-E", "-dM"] + cflags + [hh])))
    in_errno, in_signal = defined_in("errno.h"), defined_in("signal.h")
    names, errnos, sigs = set(), set(), set()
    for line in macros.splitlines():
        m = re.match(r"#define (\w+) (.+)$", line)
        if not m:
            continue
        name, val = m.group(1), m.group(2)
        if '"' in val or "'" in val or "{" in val:
            continue
        if re.fullmatch(r"E[A-Z0-9]+", name) and name in in_errno and name not in ("EOF", "ELAST"):
            errnos.add(name)
        elif re.fullmatch(r"SIG[A-Z0-9]+", name) and name in in_signal and name not in ("SIGRTMIN", "SIGRTMAX", "SIGEV_NONE", "SIGEV_SIGNAL", "SIGEV_THREAD", "SIGSTKSZ"):
            sigs.add(name)
        elif PATTERN.match(name) and not EXCLUDE.match(name):
            names.add(name)

    # Ask cgo for the values, a few at a time, dropping what it cannot
    # evaluate (a macro that is not an integer constant).
    def values(names):
        out = {}
        pending = sorted(names)
        while pending:
            src = os.path.join(tmp, "_const.go")
            body = "package " + pkg + "\n\n/*\n" + INCLUDES + "*/\nimport \"C\"\n\nconst (\n"
            body += "".join("\t%s = C.%s\n" % (n, n) for n in pending) + ")\n"
            open(src, "w").write(body)
            p = subprocess.run([gotool, "tool", "cgo", "-godefs", "--"] + cflags + ["_const.go"],
                               cwd=tmp, capture_output=True, text=True, env=dict(os.environ, GOARCH="amd64"))
            if p.returncode == 0:
                for line in p.stdout.splitlines():
                    m = re.match(r"\s*(\w+)\s*=\s*(-?0x[0-9a-f]+|-?\d+)\s*$", line)
                    if m:
                        out[m.group(1)] = int(m.group(2), 0)
                return out
            bad = set(re.findall(r"C\.(\w+)", p.stderr)) | set(re.findall(r"could not determine kind of name for C\.(\w+)", p.stderr))
            bad &= set(pending)
            if not bad:
                sys.exit("cgo failed:\n" + p.stderr)
            pending = [n for n in pending if n not in bad]
        return out

    consts = values(names)
    evals = values(errnos)
    svals = values(sigs)

# errno strings: newlib's comments, e.g. "#define EPERM 1 /* Not owner */".
# Read the header files the preprocessor used for <errno.h>.
estr = {}
deps = run(["gcc", "-M"] + cflags + ["-x", "c", "-"], input="#include <errno.h>\n")
for path in deps.replace("\\\n", " ").split()[2:]:
    if not os.path.exists(path):
        continue
    for line in open(path, errors="replace"):
        m = re.match(r"#\s*define\s+(E[A-Z0-9]+)\s+\w+\s*/\*\s*(.*?)\s*\*/", line)
        if m and m.group(1) in evals and m.group(2):
            t = m.group(2)
            if len(t) > 1 and t[1].islower():
                t = t[0].lower() + t[1:]
            estr.setdefault(evals[m.group(1)], t)

SIGSTR = {
    "SIGHUP": "hangup", "SIGINT": "interrupt", "SIGQUIT": "quit",
    "SIGILL": "illegal instruction", "SIGTRAP": "trace/breakpoint trap",
    "SIGABRT": "aborted", "SIGEMT": "EMT trap", "SIGFPE": "floating point exception",
    "SIGKILL": "killed", "SIGBUS": "bus error", "SIGSEGV": "segmentation fault",
    "SIGSYS": "bad system call", "SIGPIPE": "broken pipe", "SIGALRM": "alarm clock",
    "SIGTERM": "terminated", "SIGURG": "urgent I/O condition", "SIGSTOP": "stopped (signal)",
    "SIGTSTP": "stopped", "SIGCONT": "continued", "SIGCHLD": "child exited",
    "SIGTTIN": "stopped (tty input)", "SIGTTOU": "stopped (tty output)", "SIGIO": "I/O possible",
    "SIGXCPU": "CPU time limit exceeded", "SIGXFSZ": "file size limit exceeded",
    "SIGVTALRM": "virtual timer expired", "SIGPROF": "profiling timer expired",
    "SIGWINCH": "window changed", "SIGLOST": "resource lost", "SIGUSR1": "user defined signal 1",
    "SIGUSR2": "user defined signal 2", "SIGSTKFLT": "stack fault", "SIGPWR": "power failure",
    "SIGINFO": "information request",
}


def fmt(v):
    return "-0x%x" % -v if v < 0 else "0x%x" % v


out = ["// mkerrors.py (ports/go) " + " ".join(cflags),
       "// Code generated by the command above; DO NOT EDIT.", "",
       ("//go:build leptos && amd64 && !leptoshost" if "-D__LeptOS__" in cflags else "//go:build leptos && leptoshost"), "",
       "package " + pkg, "", "const ("]
w = max(len(n) for n in consts)
out += ["\t%-*s = %s" % (w, n, fmt(consts[n])) for n in sorted(consts)]
out += [")", "", "// Errors", "const ("]
w = max(len(n) for n in evals)
out += ["\t%-*s = Errno(%s)" % (w, n, fmt(evals[n])) for n in sorted(evals)]
out += [")", "", "// Signals", "const ("]
w = max(len(n) for n in svals)
out += ["\t%-*s = Signal(%s)" % (w, n, fmt(svals[n])) for n in sorted(svals)]
out += [")", "", "// Error table", "var errors = [...]string{"]
for v in sorted(set(evals.values())):
    s = estr.get(v)
    if s is None:
        s = sorted(n for n in evals if evals[n] == v)[0].lower()
    out.append('\t%d: "%s",' % (v, s.replace('"', "'")))
out += ["}", "", "// Signal table", "var signals = [...]string{"]
seen = {}
for n in sorted(svals, key=lambda n: (svals[n], n)):
    if svals[n] not in seen and svals[n] > 0:
        seen[svals[n]] = SIGSTR.get(n, n.lower())
out += ['\t%d: "%s",' % (v, s) for v, s in sorted(seen.items())]
out += ["}", ""]
print("\n".join(out))

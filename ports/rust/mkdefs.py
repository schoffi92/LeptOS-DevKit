#!/usr/bin/env python3
"""mkdefs.py - the libc crate's constants and struct layouts for LeptOS, from
the devkit's headers.

  ./mkdefs.py consts > files/libc/src/unix/leptos/consts.rs
  ./mkdefs.py layout > test/checks/src/layout.rs   (assertions, in test/checks)
  ./mkdefs.py types                       (the scalar types, to look at)

The values come from the compiler: a table is compiled with LeptOS's headers
(as bin/leptos-cc does) and printed by a small program of this machine's.
Needs gcc; run it on Linux or in WSL.
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
DK = os.path.abspath(os.path.join(HERE, "..", ".."))
CC = os.environ.get("CC", "gcc")

HEADERS = """stddef.h stdint.h stdio.h stdlib.h string.h errno.h fcntl.h limits.h
unistd.h time.h signal.h spawn.h poll.h pthread.h sched.h semaphore.h dlfcn.h
dirent.h locale.h langinfo.h pwd.h grp.h utime.h termios.h pty.h fnmatch.h
glob.h regex.h netdb.h sys/types.h sys/stat.h sys/statvfs.h sys/time.h
sys/times.h sys/resource.h sys/select.h sys/socket.h sys/uio.h sys/mman.h
sys/ioctl.h sys/random.h sys/utsname.h sys/wait.h netinet/in.h netinet/tcp.h
arpa/inet.h""".split()

# (Rust type, regular expression of macro names). The first match gives the
# type; a macro that is no integer constant is left out.
CONSTS = [
    ("c_int", r"E(?!CHO|RA$|RA_|OF$|XIT)[A-Z0-9]+"),                     # errno
    ("mode_t", r"S_I(FMT|FIFO|FCHR|FBLK|FDIR|FREG|FLNK|FSOCK|[RWX](USR|GRP|OTH)|RWX[UGO])"),
    ("c_int", r"O_[A-Z]+|F_[A-Z0-9_]+|SEEK_(SET|CUR|END)|AT_[A-Z_]+"),
    ("c_int", r"[RWXF]_OK"),
    ("c_int", r"_SC_[A-Z0-9_]+|_PC_[A-Z0-9_]+"),
    ("c_int", r"PATH_MAX|NAME_MAX|PIPE_BUF|BUFSIZ|EOF|RAND_MAX|FILENAME_MAX|FOPEN_MAX|L_tmpnam|TMP_MAX"),
    ("c_int", r"EXIT_(SUCCESS|FAILURE)"),
    ("c_int", r"SIG(HUP|INT|QUIT|ILL|TRAP|ABRT|EMT|FPE|KILL|BUS|SEGV|SYS|PIPE|ALRM|TERM|URG|STOP|TSTP|CONT|CHLD|TTIN|TTOU|IO|POLL|XCPU|XFSZ|VTALRM|PROF|WINCH|LOST|PWR|USR1|USR2)"),
    ("c_int", r"SIG_(BLOCK|UNBLOCK|SETMASK)|SA_[A-Z]+|SI_[A-Z]+|CLD_[A-Z]+|NSIG"),
    ("c_short", r"POSIX_SPAWN_[A-Z]+"),
    ("clockid_t", r"CLOCK_(REALTIME|MONOTONIC)"),
    ("c_int", r"ITIMER_[A-Z]+|RUSAGE_[A-Z]+"),
    ("clock_t", r"CLOCKS_PER_SEC"),
    ("c_long", r"UTIME_(NOW|OMIT)"),
    ("c_short", r"POLL[A-Z]+"),
    ("size_t", r"PTHREAD_STACK_MIN"),
    ("c_int", r"PTHREAD_(MUTEX_[A-Z]+|CREATE_[A-Z]+|PROCESS_[A-Z]+|BARRIER_SERIAL_THREAD|KEYS_MAX|THREADS_MAX|DESTRUCTOR_ITERATIONS)"),
    ("c_int", r"SCHED_[A-Z]+|SEM_VALUE_MAX"),
    ("c_int", r"RTLD_(LAZY|NOW|GLOBAL|LOCAL)"),
    ("c_int", r"LC_[A-Z]+"),
    ("crate::nl_item", r"CODESET|D_T_FMT|D_FMT|T_FMT|T_FMT_AMPM|AM_STR|PM_STR|DAY_[1-7]|ABDAY_[1-7]|MON_[0-9]+|ABMON_[0-9]+|ERA|ERA_D_FMT|ERA_D_T_FMT|ERA_T_FMT|ALT_DIGITS|RADIXCHAR|THOUSEP|YESEXPR|NOEXPR|CRNCYSTR"),
    ("usize", r"NCCS"),
    ("crate::speed_t", r"B[0-9]+"),
    ("crate::tcflag_t", r"ISIG|ICANON|ECHO(E|K|NL|CTL|KE)?|NOFLSH|TOSTOP|IEXTEN|ICRNL|IXON|IXOFF|IXANY|OPOST|ONLCR|OCRNL|ONOCR|ONLRET|IGNBRK|BRKINT|IGNPAR|PARMRK|INPCK|ISTRIP|INLCR|IGNCR|IUTF8|IMAXBEL|CSIZE|CS[5-8]|CSTOPB|CREAD|PARENB|PARODD|HUPCL|CLOCAL|CBAUD|CRTSCTS"),
    ("usize", r"V(INTR|QUIT|ERASE|KILL|EOF|TIME|MIN|START|STOP|SUSP|EOL|EOL2|REPRINT|DISCARD|WERASE|LNEXT|SWTC)"),
    ("c_int", r"TC(SANOW|SADRAIN|SAFLUSH|IFLUSH|OFLUSH|IOFLUSH|OOFF|OON|IOFF|ION)"),
    ("c_ulong", r"TIOC[A-Z]+|FION[A-Z]+"),
    ("c_int", r"FNM_[A-Z]+|GLOB_[A-Z]+|REG_[A-Z]+"),
    ("c_int", r"AI_[A-Z0-9]+|EAI_[A-Z]+|NI_[A-Z]+|NI_MAX(HOST|SERV)"),
    ("c_int", r"[AP]F_[A-Z0-9]+|SOCK_[A-Z]+|SOL_[A-Z]+|SO_[A-Z]+|SOMAXCONN|MSG_[A-Z]+|SHUT_[A-Z]+"),
    ("c_int", r"IPPROTO_RAW|IP_[A-Z_]+|IPV6_[A-Z_0-9]+|TCP_[A-Z]+|INET6?_ADDRSTRLEN"),
    ("c_int", r"PROT_[A-Z]+|MAP_(SHARED|PRIVATE|FIXED|ANONYMOUS|ANON)"),
    ("c_uint", r"GRND_[A-Z]+"),
    ("c_ulong", r"ST_(RDONLY|NOSUID)"),
    ("c_int", r"WNOHANG|WUNTRACED|WCONTINUED"),
    ("c_int", r"IOV_MAX"),
    ("usize", r"FD_SETSIZE"),
]
# In libc's src/unix/mod.rs already, or not for programs.
SKIP = re.compile(r"FNM_(PERIOD|NOMATCH|CASEFOLD|PATHNAME|NOESCAPE)$|O_(BINARY|TEXT|_.*)$"
                  r"|ELAST$|EWOULDBLOCK$|CLOCKS_PER_SEC$")

STRUCTS = {     # C type: (Rust name, fields)
    "struct stat": ("stat", "st_dev st_ino st_mode st_nlink st_uid st_gid st_rdev st_size st_atim=st_atime st_mtim=st_mtime st_ctim=st_ctime st_blksize st_blocks"),
    "struct statvfs": ("statvfs", "f_bsize f_frsize f_blocks f_bfree f_bavail f_files f_ffree f_favail f_fsid f_flag f_namemax"),
    "struct dirent": ("dirent", "d_ino d_type d_name"),
    "struct timespec": ("timespec", "tv_sec tv_nsec"),
    "struct timeval": ("timeval", "tv_sec tv_usec"),
    "struct itimerval": ("itimerval", "it_interval it_value"),
    "struct tm": ("tm", "tm_sec tm_min tm_hour tm_mday tm_mon tm_year tm_wday tm_yday tm_isdst"),
    "struct tms": ("tms", "tms_utime tms_stime tms_cutime tms_cstime"),
    "struct utimbuf": ("utimbuf", "actime modtime"),
    "struct rusage": ("rusage", "ru_utime ru_stime"),
    "struct utsname": ("utsname", "sysname nodename release version machine"),
    "struct passwd": ("passwd", "pw_name pw_passwd pw_uid pw_gid pw_comment pw_gecos pw_dir pw_shell"),
    "struct group": ("group", "gr_name gr_passwd gr_gid gr_mem"),
    "struct sigaction": ("sigaction", "sa_handler=sa_sigaction sa_mask sa_flags"),
    "siginfo_t": ("siginfo_t", "si_signo si_code si_errno si_pid=_pid si_uid=_uid si_status=_status si_addr=_addr si_value=_value si_trapno"),
    "sigset_t": ("sigset_t", ""),
    "struct pollfd": ("pollfd", "fd events revents"),
    "fd_set": ("fd_set", ""),
    "struct iovec": ("iovec", "iov_base iov_len"),
    "struct msghdr": ("msghdr", "msg_name msg_namelen msg_iov msg_iovlen msg_control msg_controllen msg_flags"),
    "struct linger": ("linger", "l_onoff l_linger"),
    "struct sockaddr": ("sockaddr", "sa_family sa_data"),
    "struct sockaddr_storage": ("sockaddr_storage", "ss_family"),
    "struct sockaddr_in": ("sockaddr_in", "sin_family sin_port sin_addr sin_zero"),
    "struct sockaddr_in6": ("sockaddr_in6", "sin6_family sin6_port sin6_flowinfo sin6_addr sin6_scope_id"),
    "struct addrinfo": ("addrinfo", "ai_flags ai_family ai_socktype ai_protocol ai_addrlen ai_addr ai_canonname ai_next"),
    "struct hostent": ("hostent", "h_name h_aliases h_addrtype h_length h_addr_list"),
    "struct servent": ("servent", "s_name s_aliases s_port s_proto"),
    "struct termios": ("termios", "c_iflag c_oflag c_cflag c_lflag c_cc"),
    "struct winsize": ("winsize", "ws_row ws_col ws_xpixel ws_ypixel"),
    "struct lconv": ("lconv", "decimal_point thousands_sep grouping int_curr_symbol currency_symbol mon_decimal_point mon_thousands_sep mon_grouping positive_sign negative_sign int_frac_digits frac_digits p_cs_precedes p_sep_by_space n_cs_precedes n_sep_by_space p_sign_posn n_sign_posn int_n_cs_precedes int_n_sep_by_space int_n_sign_posn int_p_cs_precedes int_p_sep_by_space int_p_sign_posn"),
    "struct sched_param": ("sched_param", "sched_priority"),
    "pthread_attr_t": ("pthread_attr_t", ""),
    "pthread_mutex_t": ("pthread_mutex_t", ""),
    "pthread_mutexattr_t": ("pthread_mutexattr_t", ""),
    "pthread_cond_t": ("pthread_cond_t", ""),
    "pthread_condattr_t": ("pthread_condattr_t", ""),
    "pthread_rwlock_t": ("pthread_rwlock_t", ""),
    "pthread_rwlockattr_t": ("pthread_rwlockattr_t", ""),
    "pthread_barrier_t": ("pthread_barrier_t", ""),
    "pthread_barrierattr_t": ("pthread_barrierattr_t", ""),
    "sem_t": ("sem_t", ""),
    "regex_t": ("regex_t", "re_magic=__re_magic re_nsub re_endp=__re_endp re_g=__re_g"),
    "regmatch_t": ("regmatch_t", "rm_so rm_eo"),
    "glob_t": ("glob_t", "gl_pathc gl_offs gl_pathv"),
}
SCALARS = """dev_t ino_t mode_t nlink_t uid_t gid_t off_t blksize_t blkcnt_t
fsblkcnt_t fsfilcnt_t pid_t id_t key_t time_t suseconds_t useconds_t clock_t clockid_t
socklen_t sa_family_t nfds_t speed_t tcflag_t cc_t pthread_t pthread_key_t
pthread_once_t pthread_spinlock_t posix_spawnattr_t posix_spawn_file_actions_t
wchar_t wint_t nl_item locale_t regoff_t in_addr_t in_port_t ssize_t""".split()

def flags():
    inc = subprocess.check_output([CC, "-print-file-name=include"], text=True).strip()
    return ["-std=gnu11", "-w", "-fno-pic", "-nostdinc", "-U_FORTIFY_SOURCE", "-D_GNU_SOURCE",
            "-D_POSIX_TIMERS=200809L", "-D_POSIX_MONOTONIC_CLOCK=200809L", "-D__LeptOS__",
            "-isystem", DK + "/include/leptos", "-isystem", DK + "/include", "-isystem", inc]

INCLUDES = "".join("#include <%s>\n" % h for h in HEADERS)

def run(table, printer):
    with tempfile.TemporaryDirectory() as d:
        with open(d + "/t.c", "w") as f: f.write(INCLUDES + table)
        with open(d + "/p.c", "w") as f: f.write(printer)
        subprocess.check_call([CC, *flags(), "-c", d + "/t.c", "-o", d + "/t.o"])
        subprocess.check_call([CC, "-no-pie", d + "/p.c", d + "/t.o", "-o", d + "/p"])
        return subprocess.check_output([d + "/p"], text=True).splitlines()

def macros():
    out = subprocess.run([CC, *flags(), "-E", "-dM", "-"], input=INCLUDES, text=True,
                         stdout=subprocess.PIPE, check=True).stdout
    return re.findall(r"^#define (\w+) +\S", out, re.M)

def is_const(names):
    """Those names that are integer constants (found by compiling them)."""
    names = list(names)
    while True:
        src = INCLUDES + "".join("enum { __t%d = sizeof(char[(%s) == (%s) ? 1 : 1]) };\n"
                                 % (i, n, n) for i, n in enumerate(names))
        base = INCLUDES.count("\n")
        r = subprocess.run([CC, *flags(), "-fsyntax-only", "-fmax-errors=0", "-xc", "-"], input=src,
                           text=True, stderr=subprocess.PIPE)
        bad = {int(m) - base - 1 for m in re.findall(r"^<stdin>:(\d+):\d+: error", r.stderr, re.M)}
        if not bad:
            assert r.returncode == 0, r.stderr
            return names
        names = [n for i, n in enumerate(names) if i not in bad]

def consts():
    pats = [(t, re.compile("(?:%s)$" % p)) for t, p in CONSTS]
    want = {}
    for n in macros():
        if SKIP.match(n): continue
        for i, (t, p) in enumerate(pats):
            if p.match(n):
                want[n] = (i, t)
                break
    good = is_const(sorted(want))
    table = "const long long lept_v[] = {%s};\n" % ",".join("(long long)(%s)" % n for n in good)
    vals = run(table, '#include <stdio.h>\nextern const long long lept_v[];\nint main(void){for(int i=0;i<%d;i++)printf("%%lld\\n",lept_v[i]);return 0;}\n' % len(good))
    rows = sorted((want[n][0], int(v), n, want[n][1]) for n, v in zip(good, vals))
    print("// Made by ports/rust/mkdefs.py from LeptOS's headers (" + open(DK + "/VERSION").read().split("\n")[0] + "): do not edit.")
    print("use crate::prelude::*;")
    print("use crate::{clockid_t, mode_t};")
    last = None
    for g, v, n, t in rows:
        if g != last: print()
        last = g
        # A flag above INT_MAX, or a -1 of an unsigned type, wraps as in C.
        if t in ("c_int", "c_short"): v = (v + 2**31) % 2**32 - 2**31
        print("pub const %s: %s = %d;" % (n, t, v))
    print("\npub const EWOULDBLOCK: c_int = EAGAIN;")

def layout():
    rows, exprs = [], []
    for c, (r, fields) in STRUCTS.items():
        rows += [("size", r, ""), ("align", r, "")]
        exprs += ["sizeof(%s)" % c, "_Alignof(%s)" % c]
        for f in fields.split():
            cf, _, rf = f.partition("=")
            rf = rf or cf
            if rf.startswith("_"): continue      # private
            rows.append(("off", r, rf)); exprs.append("offsetof(%s, %s)" % (c, cf))
    for s in SCALARS:
        rows += [("size", s, "")]; exprs += ["sizeof(%s)" % s]
    vals = run("const unsigned long lept_v[] = {%s};\n" % ",".join(exprs),
               '#include <stdio.h>\nextern const unsigned long lept_v[];\nint main(void){for(int i=0;i<%d;i++)printf("%%lu\\n",lept_v[i]);return 0;}\n' % len(exprs))
    print("// Made by mkdefs.py layout from LeptOS's headers: do not edit.")
    print("// The libc crate's types have the sizes and offsets C has: checked while compiling.")
    print("use std::mem::{align_of, offset_of, size_of};")
    for (k, r, f), v in zip(rows, vals):
        if k == "off": print("const _: () = assert!(offset_of!(libc::%s, %s) == %s);" % (r, f, v))
        else: print("const _: () = assert!(%s_of::<libc::%s>() == %s);" % (k, r, v))

def types():
    ex = []
    for s in SCALARS + list(STRUCTS):
        ex.append('{"%s", sizeof(%s), _Alignof(%s), %s}' % (s, s, s,
                  "((%s)-1 < (%s)1)" % (s, s) if s in SCALARS and s not in
                  "pthread_once_t pthread_t locale_t posix_spawnattr_t posix_spawn_file_actions_t".split() else "-1"))
    for l in run("struct r {const char *n; int s, a, g;}; const struct r lept_t[] = {%s};\n" % ",".join(ex),
                 '#include <stdio.h>\nstruct r {const char *n; int s, a, g;}; extern const struct r lept_t[];\nint main(void){for(int i=0;i<%d;i++)printf("%%s size %%d align %%d signed %%d\\n",lept_t[i].n,lept_t[i].s,lept_t[i].a,lept_t[i].g);return 0;}\n' % len(ex)):
        print(l)

{"consts": consts, "layout": layout, "types": types}[sys.argv[1]]()

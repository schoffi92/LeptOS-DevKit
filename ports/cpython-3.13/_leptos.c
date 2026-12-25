/*
 * _leptos.c - LeptOS's builtin module for CPython 3.13 (Modules/Setup.local).
 *
 * It holds what CPython needs from LeptOS's libc and doesn't get:
 * - posix_stack_size: LeptOS starts a program on a 16 KiB stack unless the
 *   program defines this (docs/c-apps.md). CPython needs Linux's 8 MiB (its
 *   C recursion limit is 10000). Threads get theirs from THREAD_STACK_SIZE
 *   (config.site).
 * - clock_getres, which libc lacks (docs/posix.md, "Time"); CPython calls it
 *   wherever there is clock_gettime (time.get_clock_info).
 * - posix_spawnattr_setschedpolicy and _setschedparam: <spawn.h> (newlib's)
 *   declares them and defines POSIX_SPAWN_SETSCHEDULER, libc lacks them.
 *   os.posix_spawn(..., scheduler=...) raises OSError(ENOTSUP); without
 *   scheduler= it doesn't call them.
 * - gethostname, which libc lacks too: uname()'s nodename, as the SQLite
 *   port does. socket.gethostname, socket.getfqdn and what uses them
 *   (email.utils.make_msgid, logging, smtplib) need it.
 * And it is a "_leptos" module, a place for LeptOS-only calls later.
 */

#include "Python.h"
#include <errno.h>
#include <spawn.h>
#include <stddef.h>
#include <string.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

const size_t posix_stack_size = 8 * 1024 * 1024;

/* The resolution of a clock: the smallest step seen between two readings
 * (of a few that differ), measured once per clock. CPython calls it with
 * the GIL held (time.get_clock_info), so the table needs no lock. */
int
clock_getres(clockid_t clk, struct timespec *res)
{
    static struct { clockid_t clk; long ns; } known[8];
    static int nknown;
    long best = 0;

    for (int i = 0; i < nknown; i++) {
        if (known[i].clk == clk) {
            best = known[i].ns;
            break;
        }
    }
    if (best == 0) {
        struct timespec a, b;
        if (clock_gettime(clk, &a) != 0)
            return -1;                          /* errno: EINVAL */
        for (int seen = 0, tries = 0; seen < 5 && tries < 1000000; tries++) {
            if (clock_gettime(clk, &b) != 0)
                return -1;
            long d = (long)(b.tv_sec - a.tv_sec) * 1000000000L + (b.tv_nsec - a.tv_nsec);
            if (d > 0) {
                if (best == 0 || d < best)
                    best = d;
                seen++;
                a = b;
            }
        }
        if (best == 0)
            best = 1000000;                     /* a clock that doesn't move */
        if (nknown < (int)(sizeof known / sizeof known[0])) {
            known[nknown].clk = clk;
            known[nknown].ns = best;
            nknown++;
        }
    }
    if (res) {
        res->tv_sec = best / 1000000000L;
        res->tv_nsec = best % 1000000000L;
    }
    return 0;
}

int
posix_spawnattr_setschedpolicy(posix_spawnattr_t *attr, int policy)
{
    (void)attr; (void)policy;
    return ENOTSUP;
}

int
posix_spawnattr_setschedparam(posix_spawnattr_t *attr, const struct sched_param *param)
{
    (void)attr; (void)param;
    return ENOTSUP;
}

int
gethostname(char *name, size_t len)
{
    struct utsname u;
    if (uname(&u) != 0)
        return -1;
    if (strlen(u.nodename) >= len) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(name, u.nodename);
    return 0;
}

static struct PyModuleDef_Slot leptos_slots[] = {
    {Py_mod_multiple_interpreters, Py_MOD_PER_INTERPRETER_GIL_SUPPORTED},
    {Py_mod_gil, Py_MOD_GIL_NOT_USED},
    {0, NULL}
};

static struct PyModuleDef leptos_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "_leptos",
    .m_doc = "LeptOS-only parts of CPython.",
    .m_size = 0,
    .m_slots = leptos_slots,
};

PyMODINIT_FUNC
PyInit__leptos(void)
{
    return PyModuleDef_Init(&leptos_module);
}

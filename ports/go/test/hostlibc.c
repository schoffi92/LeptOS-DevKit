/* hostlibc.c - the host test build's libc.so.2 (ports/go/test): glibc,
 * under LeptOS's C library's name, with what LeptOS's has and glibc has
 * not. A Go program for GOOS=leptos, built with -tags leptoshost and
 * -ldflags=-I/lib64/ld-linux-x86-64.so.2, runs on it.
 *
 *   cc -O2 -shared -fPIC -o libc.so.2 hostlibc.c -Wl,-soname,libc.so.2 \
 *      -Wl,--no-as-needed -lpthread -lutil -ldl
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/auxv.h>

int *__errno(void) { return __errno_location(); }

int issetugid(void) { return getauxval(AT_SECURE) != 0; }

/* stat, lstat and fstat: glibc before 2.33 has them as inline functions
 * over __xstat and the like, and exports no such symbols. */
struct stat;
extern int __xstat(int, const char *, struct stat *);
extern int __lxstat(int, const char *, struct stat *);
extern int __fxstat(int, int, struct stat *);
#define STAT_VER 1 /* _STAT_VER_LINUX, x86-64 */
int stat(const char *path, struct stat *st) { return __xstat(STAT_VER, path, st); }
int lstat(const char *path, struct stat *st) { return __lxstat(STAT_VER, path, st); }
int fstat(int fd, struct stat *st) { return __fxstat(STAT_VER, fd, st); }

/* posix_start_dyn(...): LeptOS's crt1.o, and rt0_leptos_amd64.s, call it
 * from the program's entry with ld.so's fini function as the 7th argument,
 * having pushed it after 8 bytes of padding: so the entry's stack, argc and
 * argv and the environment as Linux lays them out, is 24 bytes above the
 * return address. It calls the program's main, which a Go program exports. */
__attribute__((used)) static void start(long *sp)
{
    int argc = (int)sp[0];
    char **argv = (char **)(sp + 1);
    char **envp = argv + argc + 1;
    int (*mainfn)(int, char **, char **) = (int (*)(int, char **, char **))dlsym(RTLD_DEFAULT, "main");
    if (!mainfn) {
        fprintf(stderr, "libc.so.2: no main\n");
        exit(127);
    }
    exit(mainfn(argc, argv, envp));
}

__asm__(
    ".globl posix_start_dyn\n"
    ".type posix_start_dyn,@function\n"
    "posix_start_dyn:\n"
    "  leaq 24(%rsp), %rdi\n"
    "  andq $-16, %rsp\n"
    "  call start\n"
    "  hlt\n");

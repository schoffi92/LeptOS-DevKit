/* wx.c - LeptOS's rule for executable memory, on Linux: mmap never gives
   it, and mprotect never makes memory writable and executable at once.
   For a Linux build of V8 or Node with LeptOS's paths:

     gcc -shared -fPIC -o wx.so wx.c && LD_PRELOAD=./wx.so node ...

   It says so when a program asks, as the refusal alone may go unseen. */
#define _GNU_SOURCE
#include <errno.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

static void say(const char *s, size_t n) { (void)!write(2, s, n); }

void *mmap(void *a, size_t n, int prot, int flags, int fd, off_t off)
{
    if (prot & PROT_EXEC) {
        say("wx: mmap asked for PROT_EXEC\n", 29);
        errno = EACCES;
        return MAP_FAILED;
    }
    return (void *)syscall(SYS_mmap, a, n, prot, flags, fd, off);
}
void *mmap64(void *, size_t, int, int, int, off_t) __attribute__((alias("mmap")));

int mprotect(void *a, size_t n, int prot)
{
    if ((prot & PROT_WRITE) && (prot & PROT_EXEC)) {
        say("wx: mprotect asked for W+X\n", 27);
        errno = EACCES;
        return -1;
    }
    return (int)syscall(SYS_mprotect, a, n, prot);
}

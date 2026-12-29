/* sys.c - see sys.h. */
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <lept/clip.h>
#include <leptos/dlfcn.h>
#include <rat/abi.h>
#include "sys.h"

#define MSG_WAKE 0x50440001             /* means nothing to MGF: it only wakes up */
#define OLD_MAX  255

/* A kernel call (rat/abi.h): int 0x80, the number and the result in rax. */
static int64_t kcall(uint64_t n, uint64_t a, uint64_t b, uint64_t c)
{
    int64_t r;
    __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "memory", "cc");
    return r;
}

void sys_poke(void)
{
    struct rat_message m = { .type = MSG_WAKE };
    kcall(SYS_SEND, (uint64_t)kcall(SYS_GETPID, 0, 0, 0), (uintptr_t)&m, 0);
}

static size_t whole_letters(const char *text, size_t n, size_t max)
{
    if (n <= max) return n;
    while (max > 0 && ((unsigned char)text[max] & 0xC0) == 0x80) max--;
    return max;
}

/* libgfx 2.7 takes 4096 bytes. Before it, the clipboard held 255. */
size_t sys_copy(const char *text, size_t n)
{
    typedef int64_t (*set_fn)(const char *, size_t);
    void *lib = dlopen("libgfx.so.2", RTLD_NOW);
    set_fn set = lib ? (set_fn)dlsym(lib, "clip_set_text") : NULL;
    if (set) {
        n = whole_letters(text, n, CLIP_TEXT_MAX);
        return set(text, n) < 0 ? 0 : n;
    }
    struct { uint32_t op, kind; char text[OLD_MAX + 1]; } q = { .op = CLIP_SET, .kind = CLIP_KIND_TEXT };
    int64_t status = -1, pid = kcall(SYS_LOOKUP, (uintptr_t)"clip", 0, 0);
    if (pid < 0) return 0;
    n = whole_letters(text, n, OLD_MAX);
    memcpy(q.text, text, n);
    struct rat_call c = { (uintptr_t)&q, sizeof q, (uintptr_t)&status, sizeof status };
    return kcall(SYS_CALL, (uint64_t)pid, (uintptr_t)&c, 0) < 0 || status < 0 ? 0 : n;
}

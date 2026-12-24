#pragma once

/*
 * <setjmp.h>: newlib's, plus POSIX.1's sigsetjmp and siglongjmp, which
 * newlib declares only for Cygwin and RTEMS.
 *
 * A sigjmp_buf is a jmp_buf (newlib's x86-64 one: 8 words, the
 * callee-saved registers, rsp and the return address) followed by two
 * more words: whether sigsetjmp saved the signal mask, and that mask.
 * posix/sigjmp.asm reads and writes them at these offsets.
 */

#include_next <setjmp.h>
#include <signal.h>

#define __LEPT_SIGJMP_SAVED 8           /* words: byte offset 64 */
#define __LEPT_SIGJMP_MASK  9           /* byte offset 72 */

typedef long long sigjmp_buf[_JBLEN + 2];

#ifdef __cplusplus
extern "C" {
#endif

int sigsetjmp(sigjmp_buf env, int savemask) __attribute__((__returns_twice__));
void siglongjmp(sigjmp_buf env, int val) __attribute__((__noreturn__));

#ifdef __cplusplus
}
#endif

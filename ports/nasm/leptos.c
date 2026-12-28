/* leptos.c - linked into nasm and ndisasm: a LeptOS program starts on 16 KiB
 * of stack without it, and NASM's preprocessor recurses. */
#include <stddef.h>

const size_t posix_stack_size = 8 * 1024 * 1024;

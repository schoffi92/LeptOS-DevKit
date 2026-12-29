#pragma once

/* Memory mapping, LeptOS version (docs/posix.md, "Memory"). */

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PROT_NONE   0x0
#define PROT_READ   0x1
#define PROT_WRITE  0x2
#define PROT_EXEC   0x4     /* never together with PROT_WRITE (W^X): EACCES */

#define MAP_SHARED    0x01
#define MAP_PRIVATE   0x02
#define MAP_FIXED     0x10
#define MAP_ANONYMOUS 0x20
#define MAP_ANON      MAP_ANONYMOUS
#define MAP_NORESERVE 0x4000        /* each page's memory comes at its first use */
#define MAP_FIXED_NOREPLACE 0x100000    /* as MAP_FIXED, but EEXIST if something is there */
#define MAP_STACK     0             /* nothing special here */
#define MAP_NOCORE    0

#define MADV_NORMAL     0
#define MADV_RANDOM     1
#define MADV_SEQUENTIAL 2
#define MADV_WILLNEED   3
#define MADV_DONTNEED   4           /* the contents go: the pages read as zeros */
#define MADV_FREE       8           /* here the same */
#define POSIX_MADV_NORMAL     0
#define POSIX_MADV_RANDOM     1
#define POSIX_MADV_SEQUENTIAL 2
#define POSIX_MADV_WILLNEED   3
#define POSIX_MADV_DONTNEED   4

#define MAP_FAILED ((void *)-1)

void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset);
int munmap(void *addr, size_t length);
int mprotect(void *addr, size_t length, int prot);
int madvise(void *addr, size_t length, int advice);
int posix_madvise(void *addr, size_t length, int advice);

/* LeptOS's, for JIT compilers: the same new memory (zeros, at most 64 MiB)
   mapped twice, at *write to write to and at *exec to run code from.
   Threads can so run code while another makes more; a JIT of one thread
   can as well switch pages with mprotect. A process may have 8 such pairs
   or so. After fork, parent and child share the memory. 0 or an errno. */
int jit_map_np(size_t length, void **write, void **exec);
int jit_unmap_np(void *write, void *exec);

#ifdef __cplusplus
}
#endif

/* posix_memalign.c - posix_memalign on LeptOS's aligned_alloc, which libc
   has (posix_memalign it has not). libc++abi uses it for exceptions of
   over-aligned types, and so may other C++ code. The memory is freed with
   free(). Built into libc++abi.a by build.sh. */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

int posix_memalign(void **out, size_t alignment, size_t size)
{
    void *p;
    if (alignment < sizeof(void *) || (alignment & (alignment - 1)) != 0)
        return EINVAL;
    if (size == 0)
        size = 1;
    if (size > SIZE_MAX - alignment)
        return ENOMEM;
    size = (size + alignment - 1) & ~(alignment - 1);   /* aligned_alloc wants a multiple */
    p = aligned_alloc(alignment, size);
    if (!p)
        return ENOMEM;
    *out = p;
    return 0;
}

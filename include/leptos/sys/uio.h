#pragma once

/* <sys/uio.h> - reading and writing several buffers in one call. */

#include <sys/types.h>

struct iovec {
    void  *iov_base;
    size_t iov_len;
};

#define IOV_MAX 64

#ifdef __cplusplus
extern "C" {
#endif

ssize_t readv(int fd, const struct iovec *iov, int count);
ssize_t writev(int fd, const struct iovec *iov, int count);

#ifdef __cplusplus
}
#endif

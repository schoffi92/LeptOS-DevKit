/* link.h: a stream of bytes to and from the agent in the guest (a virtio
   console device with one port, which Linux calls /dev/vport*p0). */
#ifndef LINK_H
#define LINK_H

#include <stddef.h>

struct device *link_device(void (*received)(const void *p, size_t n));  /* called in the device's thread */
int link_send(const void *p, size_t n);         /* from any thread: 0, or -1: no memory */

struct device *random_device(void);

#endif
